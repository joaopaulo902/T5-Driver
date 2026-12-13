# **Trabalho Device Driver mdsk**

Nome: João Paulo Zalamena Correa Lima

Cartão: 00589720

## **Relatório**

### **Descrição do ambiente**

| Item | Valor | Comando que comprova |
| :---- | :---- | :---- |
| Software de virtualização | Oracle VirtualBox 7.2.6 | Ajuda \> Sobre, no VirtualBox |
| Arquitetura da VM | x86\_64 | uname \-m |
| Distribuição | Ubuntu 26.04 LTS Desktop | cat /etc/os-release |
| Kernel em execução | 7.0.0-48-generic | uname \-r |
| Origem do kernel | Distribuição (pacote linux-image-7.0.0-48-generic) | dpkg \-l 'linux-image\*' \| grep ^ii |
| Compilador | gcc \[versão\] | gcc \--version |
| Make | GNU Make \[versão\] | make \--version |
| Kernel headers | linux-headers-7.0.0-48-generic | dpkg \-l 'linux-headers\*' \| grep ^ii e ls \-l /lib/modules/\$(uname \-r)/build |
| Secure Boot | Não se aplica (VM com firmware BIOS) | mokutil \--sb-state |

Justificativa da versão do kernel: Por facilidade de instalação, foi usado o kernel linux na versão 7.0, pois é o kernel padrão da distribuição Ubuntu 26.04 LTS, que era a mais recente estável disponível para instalação do .iso. Além disso, essa versão apresenta interface compatível com a 6.18 recomendada no roteiro.

### **Bibliotecas (header files) necessárias à compilação de drivers**

Um módulo do kernel não pode usar a biblioteca C padrão (libc, stdio.h, stdlib.h), pois roda em espaço de kernel e só enxerga funções exportadas pelo próprio kernel. Para isso, com o auxílio dos materiais recomendados pelo professor, assim como com ferramentas de IA, incorporei o uso de bibliotecas equivalentes, mas que rodam com permissões de nível de kernel: linux/module.h e linux/init.h (carga, remoção e licença do módulo); linux/fs.h (struct file\_operations e números de dispositivo); linux/cdev.h (registro dos dispositivos de caracteres); linux/device.h (criação dos arquivos em /dev); linux/uaccess.h (copy\_to\_user e copy\_from\_user); linux/mutex.h (sincronização); e linux/slab.h (kzalloc e kfree). Esses headers vêm do pacote linux-headers e devem corresponder exatamente à versão do kernel em execução.

### **Concorrência na implementação de drivers**

O código de um driver pode ser executado ao mesmo tempo por vários processos, em vários núcleos, e ainda sofrer preempção no meio de uma operação. A estrutura de acesso ao vetor está sujeita a condições de corrida: duas escritas simultâneas podem intercalar bytes, e dois open() simultâneos podem ambos ver o dispositivo como livre. A solução comumente adotada é delimitar seções críticas com primitivas de sincronização do kernel. O mutex é adequado quando a seção crítica pode dormir, como ocorre nos métodos copy\_to\_user/copy\_from\_user, que podem provocar falta de página; spinlocks não permitem dormir e são reservados a seções curtas ou a contexto de interrupção. 

### **Compilação, ligação e carregamento do código do driver**

Sobre a compilação do código do driver, foi usado o auxílio de Inteligência Artificial para garantir que a compilação do módulo de kernel segue as regras, flags e configurações da versão do kernel rodando na VM. O gcc gera mdsk.o; o *modpost* verifica os símbolos externos usados e gera mdsk.mod.c com metadados (vermagic, dependências, licença); a ligação produz mdsk.ko, ainda não ligado ao kernel. A ligação final ocorre no carregamento: insmod passa o arquivo à chamada de sistema init\_module/finit\_module, e o kernel aloca memória, aplica as relocações, resolve os símbolos pela tabela de símbolos exportados, confere vermagic e licença e executa a função de module\_init. lsmod lista os módulos carregados (lendo /proc/modules) e rmmod chama delete\_module, que executa a função de module\_exit, desde que o contador de uso seja zero.

### **Tabela de símbolos do kernel e sua finalidade**

A tabela de símbolos do kernel associa nomes de funções e variáveis globais aos seus endereços na memória do kernel. Ela é o que permite a ligação dinâmica de módulos: quando mdsk.ko chama cdev\_add ou copy\_to\_user, o carregador procura esses nomes na tabela e preenche os endereços no código do módulo. Apenas símbolos exportados explicitamente com EXPORT\_SYMBOL (ou EXPORT\_SYMBOL\_GPL, restrito a módulos com licença compatível com A Licença Pública Geral de uso do objeto) ficam visíveis para módulos; isso define a interface pública do kernel e protege funções internas, fazendo uma conexão com os capítulos do livro do Silberschatz. 

### **Parâmetros de drivers**

Parâmetros permitem configurar um módulo no momento do carregamento, sem recompilá-lo. São variáveis globais do módulo declaradas com a macro module\_param(nome, tipo, permissão) (ou module\_param\_array para vetores), definida em linux/moduleparam.h; os tipos suportados incluem int, uint, long, bool, charp (string), entre outros. Para módulos embutidos no kernel, podem ser passados na linha de boot como modulo.parametro=valor. O argumento de permissão define se o parâmetro aparece em /sys/module/nome/parameters/ e se pode ser lido ou alterado em tempo de execução (0 oculta o arquivo). Usos típicos são escolher o número major, o tamanho de um buffer, o número de dispositivos ou ativar mensagens de depuração. Como o valor vem do usuário, o driver deve validá-lo em module\_init.

## **Instruções de compilação e execução**

Os comandos devem ser executados dentro da VM, com o usuário comum, na pasta `mdsk`, que contém `mdsk.c`, `Makefile` e `teste.c`. O caminho até ela não pode conter espaços.

### **1. Instalação das dependências**

```bash
sudo apt update
sudo apt install build-essential linux-headers-$(uname -r)
ls -l /lib/modules/$(uname -r)/build
```

O último comando confirma que os headers correspondem ao kernel em execução.

### **2. Compilação do módulo**

```bash
make
modinfo mdsk.ko
```

O `make` gera o arquivo `mdsk.ko`. Ele só carrega na versão do kernel para a qual foi compilado; em outra versão, é preciso compilar de novo. O código requer kernel 6.4 ou mais novo.

### **3. Carregamento do módulo**

```bash
sudo insmod mdsk.ko
lsmod | grep mdsk
sudo dmesg | tail -n 30
ls -l /dev/mdsk*
```

Devem aparecer os dispositivos `/dev/mdsk0` e `/dev/mdsk1`.

### **4. Compilação e execução dos testes**

```bash
gcc -Wall -Wextra -O2 -o teste teste.c
sudo ./teste
```

A última linha da saída deve indicar `21 de 21 verificacoes OK`.

### **5. Remoção do módulo**

Com os dispositivos fechados:

```bash
sudo rmmod mdsk
lsmod | grep mdsk
ls -l /dev/mdsk*
```

O módulo não deve mais ser listado, e os arquivos em `/dev` deixam de existir.

### **6. Limpeza (opcional)**

```bash
make clean
```

Esse comando remove os arquivos gerados na compilação, inclusive o `mdsk.ko`.

Como alternativa, `bash evidencias.sh` executa os passos 1 a 5 e grava os comandos e as saídas em `evidencias.txt`.
