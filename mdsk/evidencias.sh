#!/bin/bash
# Executa o roteiro completo na VM e grava comandos e saidas em evidencias.txt.
# Uso (na pasta do projeto, como usuario comum):  bash evidencias.sh

cd "$(dirname "$0")" || exit 1
sudo -v || exit 1
export LC_ALL=C.UTF-8
exec > >(tee evidencias.txt) 2>&1

secao() { printf '\n########## %s ##########\n' "$1"; }
roda()  { printf '\n$ %s\n' "$1"; bash -c "$1"; }

secao "1. Identificacao do ambiente"
roda 'date'
roda 'systemd-detect-virt'
roda 'uname -a'
roda 'uname -r'
roda 'uname -m'
roda 'cat /etc/os-release'

secao "2. Ferramentas de desenvolvimento"
roda 'sudo apt-get update -qq'
roda 'sudo apt-get install -y build-essential linux-headers-$(uname -r)'
roda 'gcc --version | head -n 1'
roda 'make --version | head -n 1'
roda 'dpkg -l "linux-image-$(uname -r)" "linux-headers-$(uname -r)" build-essential | grep ^ii'
roda 'ls -l /lib/modules/$(uname -r)/build'

secao "3. Compilacao do modulo"
lsmod | grep -q '^mdsk ' && roda 'sudo rmmod mdsk'
roda 'make clean'
roda 'make'
if [ ! -f mdsk.ko ]; then
	echo "ERRO: mdsk.ko nao foi gerado."
	exit 1
fi
roda 'ls -l mdsk.ko'
roda 'modinfo ./mdsk.ko'

secao "4. Carregamento do modulo"
if ! roda 'sudo insmod mdsk.ko'; then
	echo "ERRO: insmod falhou."
	roda 'sudo dmesg | tail -n 30'
	exit 1
fi
sudo udevadm settle
roda 'lsmod | grep mdsk'
roda 'sudo dmesg | tail -n 5'

secao "5. Verificacao dos dispositivos"
roda 'ls -l /dev/mdsk*'
roda 'ls -l /sys/class/mdsk'
roda 'grep mdsk /proc/devices'

secao "6. Testes manuais"
echo; echo "-- vetor inicia zerado (0 bytes diferentes de zero, 32768 no total)"
roda "sudo cat /dev/mdsk0 | tr -d '\\000' | wc -c"
roda 'sudo cat /dev/mdsk0 | wc -c'
echo; echo "-- escrita por mdsk0, leitura por mdsk1"
roda 'echo ola | sudo tee /dev/mdsk0'
roda 'sudo head -c 4 /dev/mdsk1 | od -c'
echo; echo "-- escrever 40 KiB para em 32768 bytes"
roda 'sudo dd if=/dev/urandom of=/dev/mdsk0 bs=1024 count=40'
echo; echo "-- rmmod com dispositivo aberto deve falhar"
roda 'sudo sh -c "exec 3</dev/mdsk0; rmmod mdsk"'

secao "7. Aplicacao de teste"
roda 'gcc -Wall -Wextra -O2 -o teste teste.c'
roda 'sudo ./teste'
echo "codigo de saida: $?"
roda 'sudo dmesg | tail -n 30'

secao "8. Remocao do modulo"
roda 'sudo rmmod mdsk'
roda 'lsmod | grep mdsk || echo "(modulo nao esta carregado)"'
roda 'ls -l /dev/mdsk*'
roda 'sudo dmesg | tail -n 3'

printf '\nFim. Saida gravada em evidencias.txt\n'
