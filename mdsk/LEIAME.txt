mdsk - device driver com dois dispositivos de caracteres (/dev/mdsk0 e
/dev/mdsk1) sobre um mesmo vetor de 32 KiB.

Ambiente: Ubuntu 26.04 LTS x86_64, kernel 7.0.0-48-generic, em VM VirtualBox.
O mdsk.ko so carrega no kernel para o qual foi compilado; em outro kernel,
recompile. O codigo exige kernel 6.4 ou mais novo (class_create com um
argumento). Copie a pasta para o disco da VM (ex.: ~/mdsk) e evite caminhos
com espacos, que o kbuild nao aceita.

1. Dependencias
     sudo apt update
     sudo apt install build-essential linux-headers-$(uname -r)
     ls -l /lib/modules/$(uname -r)/build

2. Compilacao do modulo
     make
     modinfo mdsk.ko

3. Carregamento
     sudo insmod mdsk.ko
     lsmod | grep mdsk
     sudo dmesg | tail -n 30
     ls -l /dev/mdsk*

4. Testes
     gcc -Wall -Wextra -O2 -o teste teste.c
     sudo ./teste
   Deve terminar com "21 de 21 verificacoes OK".

5. Remocao (com os dispositivos fechados)
     sudo rmmod mdsk
     lsmod | grep mdsk
     ls -l /dev/mdsk*

6. Limpeza (apaga tambem o mdsk.ko)
     make clean

Evidencias: "bash evidencias.sh" executa os passos 1 a 5 e grava os comandos
e as saidas em evidencias.txt.
