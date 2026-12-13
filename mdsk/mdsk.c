// SPDX-License-Identifier: GPL-2.0
/*
 * mdsk - dois dispositivos de caracteres (/dev/mdsk0 e /dev/mdsk1) que
 *        compartilham um mesmo vetor de 32 KiB na memoria do kernel.
 *
 * - Cada dispositivo pode ser aberto por um processo de cada vez (-EBUSY).
 * - Cada abertura tem seu proprio ponteiro de posicao (f_pos da struct file),
 *   que comeca em 0; os ponteiros de mdsk0 e mdsk1 sao independentes.
 * - Um unico mutex protege o vetor e os indicadores de "aberto".
 * - O conteudo do vetor persiste enquanto o modulo estiver carregado.
 */

#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/minmax.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/uaccess.h>

#define MDSK_NAME	"mdsk"
#define MDSK_SIZE	32768	/* capacidade do vetor: 32 KiB */
#define MDSK_COUNT	2	/* mdsk0 e mdsk1 */

/* Estado de cada dispositivo. */
struct mdsk_dev {
	struct cdev cdev;
	bool is_open;		/* protegido por mdsk_mutex */
	int index;		/* 0 = mdsk0, 1 = mdsk1 */
};

/* Estado do modulo, comum aos dois dispositivos. */
static struct mdsk_dev mdsk_devs[MDSK_COUNT];
static char *mdsk_buffer;	/* vetor compartilhado; protegido por mdsk_mutex */
static DEFINE_MUTEX(mdsk_mutex);
static dev_t mdsk_devt;		/* major + primeiro minor */
static struct class *mdsk_class;

static int mdsk_open(struct inode *inode, struct file *filp)
{
	struct mdsk_dev *dev = container_of(inode->i_cdev, struct mdsk_dev, cdev);

	/* Testar e marcar "aberto" precisa ser uma unica operacao indivisivel. */
	if (mutex_lock_interruptible(&mdsk_mutex))
		return -ERESTARTSYS;
	if (dev->is_open) {
		mutex_unlock(&mdsk_mutex);
		pr_info("mdsk%d: abertura recusada, dispositivo em uso\n",
			dev->index);
		return -EBUSY;
	}
	dev->is_open = true;
	mutex_unlock(&mdsk_mutex);

	filp->private_data = dev;
	filp->f_pos = 0;	/* o kernel ja inicia em 0; explicita o requisito */

	pr_info("mdsk%d: aberto\n", dev->index);
	return 0;
}

static int mdsk_release(struct inode *inode, struct file *filp)
{
	struct mdsk_dev *dev = filp->private_data;

	/* Nao interruptivel: o fechamento nao pode falhar por causa de um sinal. */
	mutex_lock(&mdsk_mutex);
	dev->is_open = false;
	mutex_unlock(&mdsk_mutex);

	pr_info("mdsk%d: fechado\n", dev->index);
	return 0;
}

static ssize_t mdsk_read(struct file *filp, char __user *ubuf, size_t count,
			 loff_t *ppos)
{
	size_t not_copied;
	ssize_t ret;

	if (mutex_lock_interruptible(&mdsk_mutex))
		return -ERESTARTSYS;

	if (*ppos >= MDSK_SIZE || count == 0) {
		ret = 0;	/* fim do vetor: EOF */
		goto out;
	}

	count = min_t(size_t, count, MDSK_SIZE - *ppos);

	/* Devolve quantos bytes NAO foram copiados. */
	not_copied = copy_to_user(ubuf, mdsk_buffer + *ppos, count);
	if (not_copied == count) {
		ret = -EFAULT;
		goto out;
	}

	ret = count - not_copied;
	*ppos += ret;
out:
	mutex_unlock(&mdsk_mutex);
	return ret;
}

static ssize_t mdsk_write(struct file *filp, const char __user *ubuf,
			  size_t count, loff_t *ppos)
{
	size_t not_copied;
	ssize_t ret;

	if (mutex_lock_interruptible(&mdsk_mutex))
		return -ERESTARTSYS;

	if (count == 0) {
		ret = 0;
		goto out;
	}
	if (*ppos >= MDSK_SIZE) {
		ret = -ENOSPC;	/* retornar 0 faria programas repetirem para sempre */
		goto out;
	}

	/* Transfere apenas o que ainda couber. */
	count = min_t(size_t, count, MDSK_SIZE - *ppos);

	not_copied = copy_from_user(mdsk_buffer + *ppos, ubuf, count);
	if (not_copied == count) {
		ret = -EFAULT;
		goto out;
	}

	ret = count - not_copied;
	*ppos += ret;
out:
	mutex_unlock(&mdsk_mutex);
	return ret;
}

/*
 * Opcional no enunciado. fixed_size_llseek() rejeita (-EINVAL) posicoes
 * negativas ou maiores que MDSK_SIZE. So altera o f_pos desta abertura, nao
 * o vetor, e por isso dispensa o mdsk_mutex.
 */
static loff_t mdsk_llseek(struct file *filp, loff_t offset, int whence)
{
	return fixed_size_llseek(filp, offset, whence, MDSK_SIZE);
}

static const struct file_operations mdsk_fops = {
	.owner		= THIS_MODULE,	/* impede rmmod com dispositivo aberto */
	.open		= mdsk_open,
	.release	= mdsk_release,
	.read		= mdsk_read,
	.write		= mdsk_write,
	.llseek		= mdsk_llseek,
};

/* Registra o dispositivo i e pede a criacao de /dev/mdsk<i>. */
static int mdsk_create_device(int i)
{
	struct mdsk_dev *dev = &mdsk_devs[i];
	dev_t devt = MKDEV(MAJOR(mdsk_devt), MINOR(mdsk_devt) + i);
	struct device *device;
	int ret;

	dev->index = i;
	dev->is_open = false;
	cdev_init(&dev->cdev, &mdsk_fops);
	dev->cdev.owner = THIS_MODULE;

	/* A partir daqui o dispositivo ja pode receber chamadas. */
	ret = cdev_add(&dev->cdev, devt, 1);
	if (ret) {
		pr_err("mdsk%d: cdev_add falhou (%d)\n", i, ret);
		return ret;
	}

	device = device_create(mdsk_class, NULL, devt, NULL, MDSK_NAME "%d", i);
	if (IS_ERR(device)) {
		pr_err("mdsk%d: device_create falhou (%ld)\n", i,
		       PTR_ERR(device));
		cdev_del(&dev->cdev);
		return PTR_ERR(device);
	}

	return 0;
}

static void mdsk_destroy_device(int i)
{
	device_destroy(mdsk_class, mdsk_devs[i].cdev.dev);
	cdev_del(&mdsk_devs[i].cdev);
}

static int __init mdsk_init(void)
{
	int ret;
	int i;

	mdsk_buffer = kzalloc(MDSK_SIZE, GFP_KERNEL);	/* ja zerado */
	if (!mdsk_buffer)
		return -ENOMEM;

	ret = alloc_chrdev_region(&mdsk_devt, 0, MDSK_COUNT, MDSK_NAME);
	if (ret) {
		pr_err("alloc_chrdev_region falhou (%d)\n", ret);
		goto err_free;
	}

	/* Desde o kernel 6.4, class_create() recebe apenas o nome. */
	mdsk_class = class_create(MDSK_NAME);
	if (IS_ERR(mdsk_class)) {
		ret = PTR_ERR(mdsk_class);
		pr_err("class_create falhou (%d)\n", ret);
		goto err_region;
	}

	for (i = 0; i < MDSK_COUNT; i++) {
		ret = mdsk_create_device(i);
		if (ret)
			goto err_devices;
	}

	pr_info("carregado: major %d, %d dispositivos, vetor de %d bytes\n",
		MAJOR(mdsk_devt), MDSK_COUNT, MDSK_SIZE);
	return 0;

	/* Em caso de erro, desfaz em ordem inversa so o que ja foi feito. */
err_devices:
	while (--i >= 0)
		mdsk_destroy_device(i);
	class_destroy(mdsk_class);
err_region:
	unregister_chrdev_region(mdsk_devt, MDSK_COUNT);
err_free:
	kfree(mdsk_buffer);
	return ret;
}

static void __exit mdsk_exit(void)
{
	int i;

	for (i = MDSK_COUNT - 1; i >= 0; i--)
		mdsk_destroy_device(i);
	class_destroy(mdsk_class);
	unregister_chrdev_region(mdsk_devt, MDSK_COUNT);
	kfree(mdsk_buffer);

	pr_info("removido\n");
}

module_init(mdsk_init);
module_exit(mdsk_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Joao");
MODULE_DESCRIPTION("Dois dispositivos de caracteres sobre um vetor compartilhado de 32 KiB");
