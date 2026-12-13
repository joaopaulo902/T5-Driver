# **Trabalho Device Driver mdsk**

Nome: João Paulo Zalamena Correa Lima

Cartão: 00589720

## **Relatório**

### **Descrição do ambiente**

| Item | Valor | Comando que comprova |
| :---- | :---- | :---- |
| Software de virtualização | Oracle VirtualBox \[versão\] | Ajuda \> Sobre, no VirtualBox |
| Arquitetura da VM | \[x86\_64\] | uname \-m |
| Distribuição | Ubuntu 24.04 \[.x\] LTS Desktop | cat /etc/os-release |
| Kernel em execução | \[ex.: 6.8.0-xx-generic\] | uname \-r |
| Origem do kernel | \[Distribuição (pacote Ubuntu) ou mainline (kernel.ubuntu.com)\] | dpkg \-l 'linux-image\*' \| grep ^ii |
| Compilador | gcc \[versão\] | gcc \--version |
| Make | GNU Make \[versão\] | make \--version |
| Kernel headers | linux-headers-\[mesma versão do uname \-r\] | dpkg \-l 'linux-headers\*' \| grep ^ii e ls \-l /lib/modules/\$(uname \-r)/build |
| Secure Boot | \[desabilitado / não se aplica\] | mokutil \--sb-state |

Justificativa da versão do kernel: Por facilidade de instalação, foi usado o kernel linux na versão 7.0, pois é o kernel padrão da distribuição Ubuntu 26.04 LTS, que era a mais recente estável disponível para instalação do .iso. Além disso, essa versão apresenta interface compatível com a 6.18 recomendada no roteiro.

### **Bibliotecas (header files) necessárias à compilação de drivers**

Um módulo do kernel não pode usar a biblioteca C padrão (libc, stdio.h, stdlib.h), pois roda em espaço de kernel e só enxerga funções exportadas pelo próprio kernel. Para isso, com o auxílio dos materiais recomendados pelo professor, assim como com ferramentas de IA, incorporei o uso de bibliotecas equivalentes, mas que rodam com permissões de nível de kernel para a resolução de concorrência na implementação de drivers

O código de um driver pode ser executado ao mesmo tempo por vários processos, em vários núcleos, e ainda sofrer preempção no meio de uma operação. A estrutura de acesso ao vetor está sujeita a condições de corrida: duas escritas simultâneas podem intercalar bytes, e dois open() simultâneos podem ambos ver o dispositivo como livre. A solução comumente adotada é delimitar seções críticas com primitivas de sincronização do kernel. O mutex é adequado quando a seção crítica pode dormir, como ocorre nos métodos copy\_to\_user/copy\_from\_user, que podem provocar falta de página; spinlocks não permitem dormir e são reservados a seções curtas ou a contexto de interrupção. 

### **Compilação, ligação e carregamento do código do driver**

Sobre a compilação do código do driver, foi usado o auxílio de Inteligência Artificial para garantir que a compilação do módulo de kernel segue as regras, flags e configurações da versão do kernel rodando na VM. O gcc gera mdsk.o; o *modpost* verifica os símbolos externos usados e gera mdsk.mod.c com metadados (vermagic, dependências, licença); a ligação produz mdsk.ko, ainda não ligado ao kernel. A ligação final ocorre no carregamento: insmod passa o arquivo à chamada de sistema init\_module/finit\_module, e o kernel aloca memória, aplica as relocações, resolve os símbolos pela tabela de símbolos exportados, confere vermagic e licença e executa a função de module\_init. lsmod lista os módulos carregados (lendo /proc/modules) e rmmod chama delete\_module, que executa a função de module\_exit, desde que o contador de uso seja zero.

### **Tabela de símbolos do kernel e sua finalidade**

A tabela de símbolos do kernel associa nomes de funções e variáveis globais aos seus endereços na memória do kernel. Ela é o que permite a ligação dinâmica de módulos: quando mdsk.ko chama cdev\_add ou copy\_to\_user, o carregador procura esses nomes na tabela e preenche os endereços no código do módulo. Apenas símbolos exportados explicitamente com EXPORT\_SYMBOL (ou EXPORT\_SYMBOL\_GPL, restrito a módulos com licença compatível com A Licença Pública Geral de uso do objeto) ficam visíveis para módulos; isso define a interface pública do kernel e protege funções internas, fazendo uma conexão com os capítulos do livro do Silberschatz. 

### **Parâmetros de drivers**

Parâmetros permitem configurar um módulo no momento do carregamento, sem recompilá-lo. São variáveis globais do módulo declaradas com a macro module\_param(nome, tipo, permissão) (ou module\_param\_array para vetores), definida em linux/moduleparam.h; os tipos suportados incluem int, uint, long, bool, charp (string), entre outros. Para módulos embutidos no kernel, podem ser passados na linha de boot como modulo.parametro=valor. O argumento de permissão define se o parâmetro aparece em /sys/module/nome/parameters/ e se pode ser lido ou alterado em tempo de execução (0 oculta o arquivo). Usos típicos são escolher o número major, o tamanho de um buffer, o número de dispositivos ou ativar mensagens de depuração. Como o valor vem do usuário, o driver deve validá-lo em module\_init.