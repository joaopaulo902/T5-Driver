/*
 * teste.c - demonstra o driver mdsk em espaco de usuario.
 *
 * Compilar: gcc -Wall -Wextra -O2 -o teste teste.c
 * Executar: sudo ./teste        (com o modulo mdsk carregado)
 *
 * Cada cenario imprime as chamadas feitas, o retorno e OK/FALHOU.
 * O programa termina com 0 somente se todas as verificacoes passarem.
 */

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define DEV0		"/dev/mdsk0"
#define DEV1		"/dev/mdsk1"
#define CAPACIDADE	32768
#define BLOCO		4096
#define RODADAS		2000

static int total, falhas;

static void verifica(int ok, const char *descricao)
{
	total++;
	if (!ok)
		falhas++;
	printf("  [%s] %s\n", ok ? "  OK  " : "FALHOU", descricao);
}

static void titulo(const char *texto)
{
	printf("\n=== %s ===\n", texto);
}

/* Abre um dispositivo que deveria estar livre; sem ele nao ha como seguir. */
static int abre(const char *caminho)
{
	int fd = open(caminho, O_RDWR);

	if (fd < 0) {
		printf("  open(%s) = -1 (%s)\n", caminho, strerror(errno));
		fprintf(stderr, "Modulo carregado? Executando com sudo? Dispositivo livre?\n");
		exit(EXIT_FAILURE);
	}
	printf("  open(%s) = %d\n", caminho, fd);
	return fd;
}

static ssize_t escreve(int fd, const char *nome, const void *buf, size_t n)
{
	ssize_t r = write(fd, buf, n);
	int erro = errno;

	printf("  write(%s, %zu bytes) = %zd%s%s\n", nome, n, r,
	       r < 0 ? " -> " : "", r < 0 ? strerror(erro) : "");
	errno = erro;
	return r;
}

static ssize_t le(int fd, const char *nome, void *buf, size_t n)
{
	ssize_t r = read(fd, buf, n);
	int erro = errno;

	printf("  read(%s, %zu bytes) = %zd%s%s\n", nome, n, r,
	       r < 0 ? " -> " : "", r < 0 ? strerror(erro) : "");
	errno = erro;
	return r;
}

static off_t posicao(int fd)
{
	return lseek(fd, 0, SEEK_CUR);
}

static void mostra_posicoes(int fd0, int fd1)
{
	printf("  posicoes: mdsk0 = %lld, mdsk1 = %lld\n",
	       (long long)posicao(fd0), (long long)posicao(fd1));
}

/* Cenarios 1 a 4: abertura simultanea, compartilhamento e ponteiros. */
static void testa_compartilhamento(void)
{
	static const char msg1[] = "Ola do mdsk0";
	static const char msg2[] = "Segunda mensagem";
	const size_t n1 = sizeof(msg1) - 1, n2 = sizeof(msg2) - 1;
	char buf[64];
	ssize_t r;
	int fd0, fd1;

	titulo("1. Abertura simultanea de mdsk0 e mdsk1");
	fd0 = abre(DEV0);
	fd1 = abre(DEV1);
	verifica(fd0 >= 0 && fd1 >= 0, "os dois dispositivos estao abertos ao mesmo tempo");
	mostra_posicoes(fd0, fd1);
	verifica(posicao(fd0) == 0 && posicao(fd1) == 0, "ponteiros comecam no inicio do vetor");

	titulo("2. Escrita atraves de mdsk0");
	printf("  mensagem: \"%s\"\n", msg1);
	r = escreve(fd0, "mdsk0", msg1, n1);
	verifica(r == (ssize_t)n1, "todos os bytes foram escritos");
	mostra_posicoes(fd0, fd1);
	verifica(posicao(fd0) == (off_t)n1 && posicao(fd1) == 0, "so o ponteiro de mdsk0 avancou");

	titulo("3. Leitura dos mesmos dados atraves de mdsk1");
	r = le(fd1, "mdsk1", buf, n1);
	printf("  lido: \"%.*s\"\n", r > 0 ? (int)r : 0, buf);
	verifica(r == (ssize_t)n1 && memcmp(buf, msg1, n1) == 0, "dados lidos por mdsk1 = dados escritos por mdsk0");

	titulo("4. Independencia dos ponteiros");
	printf("  mensagem: \"%s\"\n", msg2);
	escreve(fd0, "mdsk0", msg2, n2);
	mostra_posicoes(fd0, fd1);
	verifica(posicao(fd0) == (off_t)(n1 + n2) && posicao(fd1) == (off_t)n1,
		 "cada ponteiro avancou so com as operacoes do seu dispositivo");
	r = le(fd1, "mdsk1", buf, n2);
	printf("  lido: \"%.*s\"\n", r > 0 ? (int)r : 0, buf);
	verifica(r == (ssize_t)n2 && memcmp(buf, msg2, n2) == 0, "mdsk1 continuou de onde tinha parado");

	printf("  fechando e reabrindo mdsk1\n");
	close(fd1);
	fd1 = abre(DEV1);
	mostra_posicoes(fd0, fd1);
	verifica(posicao(fd1) == 0 && posicao(fd0) == (off_t)(n1 + n2),
		 "mdsk1 voltou ao inicio e mdsk0 ficou onde estava");
	r = le(fd1, "mdsk1", buf, n1);
	verifica(r == (ssize_t)n1 && memcmp(buf, msg1, n1) == 0, "o conteudo foi preservado apos o fechamento");

	close(fd0);
	close(fd1);
}

/* Cenario 5: escrita parcial, ENOSPC e EOF. */
static void testa_limite(void)
{
	static char bloco[BLOCO], lido[CAPACIDADE];
	const off_t resto = 8;
	size_t soma = 0, i;
	int fd0, fd1, letra = 0, iguais = 1;
	ssize_t r;

	titulo("5. Limite de capacidade do vetor (32768 bytes)");
	fd0 = abre(DEV0);
	fd1 = abre(DEV1);

	/* Bloco n preenchido com a letra 'A' + n. */
	while (soma < CAPACIDADE) {
		memset(bloco, 'A' + letra++, sizeof(bloco));
		r = escreve(fd0, "mdsk0", bloco, sizeof(bloco));
		if (r <= 0)
			break;
		soma += r;
	}
	printf("  total escrito = %zu\n", soma);
	verifica(soma == CAPACIDADE, "o vetor foi preenchido por completo");

	errno = 0;
	r = escreve(fd0, "mdsk0", bloco, sizeof(bloco));
	verifica(r == -1 && errno == ENOSPC, "escrita com o vetor cheio falha com ENOSPC");

	printf("  lseek(mdsk0, %lld)\n", (long long)(CAPACIDADE - resto));
	lseek(fd0, CAPACIDADE - resto, SEEK_SET);
	r = escreve(fd0, "mdsk0", "12345678901234567890", 20);
	verifica(r == resto, "escrita parcial: transferiu so os 8 bytes que cabiam");
	verifica(posicao(fd0) == CAPACIDADE, "ponteiro parou exatamente no fim do vetor");

	soma = 0;
	while (soma < CAPACIDADE) {
		r = read(fd1, lido + soma, sizeof(lido) - soma);
		if (r <= 0)
			break;
		soma += r;
	}
	printf("  total lido por mdsk1 = %zu\n", soma);
	for (i = 0; i < soma && i < CAPACIDADE - (size_t)resto; i++)
		if (lido[i] != (char)('A' + i / BLOCO))
			iguais = 0;
	verifica(soma == CAPACIDADE && iguais &&
		 memcmp(lido + CAPACIDADE - resto, "12345678", resto) == 0,
		 "conteudo lido por mdsk1 confere byte a byte");
	r = le(fd1, "mdsk1", bloco, sizeof(bloco));
	verifica(r == 0, "leitura no fim do vetor indica EOF (0)");

	errno = 0;
	verifica(lseek(fd1, CAPACIDADE + 1, SEEK_SET) == -1 && errno == EINVAL,
		 "lseek alem do fim e rejeitado com EINVAL");

	close(fd0);
	close(fd1);
}

/* Cenario 6: um dispositivo aberto nao pode ser aberto de novo. */
static void testa_exclusividade(void)
{
	int fd, fd2, status;
	pid_t pid;

	titulo("6. Reabertura de um dispositivo ja aberto");
	fd = abre(DEV0);

	errno = 0;
	fd2 = open(DEV0, O_RDWR);
	printf("  segundo open(%s) = %d (%s)\n", DEV0, fd2, fd2 < 0 ? strerror(errno) : "sem erro");
	verifica(fd2 == -1 && errno == EBUSY, "segunda abertura no mesmo processo falha com EBUSY");
	if (fd2 >= 0)
		close(fd2);

	fflush(stdout);
	pid = fork();
	if (pid == 0) {
		fd2 = open(DEV0, O_RDWR);
		_exit(fd2 == -1 && errno == EBUSY ? 0 : 1);
	}
	verifica(pid > 0 && waitpid(pid, &status, 0) == pid &&
		 WIFEXITED(status) && WEXITSTATUS(status) == 0,
		 "abertura por outro processo falha com EBUSY");

	close(fd);
	printf("  mdsk0 fechado\n");
	fd = abre(DEV0);
	verifica(fd >= 0, "apos o fechamento, a abertura volta a funcionar");
	close(fd);
}

/* Processo A: escreve o vetor inteiro sem parar, ate o pai o encerrar. */
static int escritor(const char *caminho, char letra)
{
	static char dados[CAPACIDADE];
	int fd = open(caminho, O_RDWR);

	if (fd < 0)
		return 1;
	memset(dados, letra, sizeof(dados));
	for (;;) {
		if (lseek(fd, 0, SEEK_SET) != 0 ||
		    write(fd, dados, sizeof(dados)) != (ssize_t)sizeof(dados))
			return 1;
	}
}

/*
 * Processo B: escreve e le o vetor inteiro. Com o mutex, cada leitura ve so
 * 'A' ou so 'B'; letras misturadas indicariam operacoes intercaladas.
 */
static int leitor_escritor(const char *caminho, char letra)
{
	static char dados[CAPACIDADE], lido[CAPACIDADE];
	int fd = open(caminho, O_RDWR), i, j;

	if (fd < 0)
		return 1;
	memset(dados, letra, sizeof(dados));
	for (i = 0; i < RODADAS; i++) {
		if (lseek(fd, 0, SEEK_SET) != 0 ||
		    write(fd, dados, sizeof(dados)) != (ssize_t)sizeof(dados) ||
		    lseek(fd, 0, SEEK_SET) != 0 ||
		    read(fd, lido, sizeof(lido)) != (ssize_t)sizeof(lido))
			return 1;
		for (j = 1; j < CAPACIDADE; j++)
			if (lido[j] != lido[0])
				return 2;
	}
	close(fd);
	return 0;
}

/* Cenario 7: escritas e leituras simultaneas pelos dois dispositivos. */
static void testa_concorrencia(void)
{
	int s0 = -1, s1 = -1;
	pid_t p0, p1;

	titulo("7. Concorrencia entre mdsk0 e mdsk1 (mutex)");
	printf("  processo A: escreve 'A' em mdsk0; processo B: escreve 'B' e le em mdsk1\n");
	printf("  B faz %d rodadas de %d bytes; A escreve sem parar ate B terminar\n",
	       RODADAS, CAPACIDADE);
	fflush(stdout);

	p0 = fork();
	if (p0 == 0)
		_exit(escritor(DEV0, 'A'));
	p1 = fork();
	if (p1 == 0)
		_exit(leitor_escritor(DEV1, 'B'));

	if (p1 > 0)
		waitpid(p1, &s1, 0);
	if (p0 > 0) {
		kill(p0, SIGTERM);
		waitpid(p0, &s0, 0);
	}
	/* Terminar pelo SIGTERM significa que nenhuma escrita de A falhou. */
	verifica(p0 > 0 && WIFSIGNALED(s0) && WTERMSIG(s0) == SIGTERM,
		 "processo A escreveu durante todo o teste, sem erros");
	verifica(p1 > 0 && WIFEXITED(s1) && WEXITSTATUS(s1) == 0, "processo B nunca leu dados intercalados");
}

int main(void)
{
	printf("Teste do driver mdsk\n");

	testa_compartilhamento();
	testa_limite();
	testa_exclusividade();
	testa_concorrencia();

	printf("\n=== Resultado: %d de %d verificacoes OK ===\n", total - falhas, total);
	return falhas ? EXIT_FAILURE : EXIT_SUCCESS;
}
