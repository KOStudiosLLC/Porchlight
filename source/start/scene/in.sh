set -e; export PATH=/opt/devkitpro/devkitARM/bin:$PATH; A="-O2 -marm -Wall -Wextra -Wno-misleading-indentation -march=armv5te -mtune=arm946e-s -fomit-frame-pointer -fno-builtin -ffunction-sections"
for f in porch tug moth way blob; do O=; case $f in tug|moth) O=-Os;; esac; arm-none-eabi-gcc $A $O -I. -fstack-usage -c $f.c -o $f.o; done
arm-none-eabi-gcc -nostdlib -mcpu=arm946e-s -T blob.ld -Wl,--no-warn-rwx-segments,-Map,blob.map porch.o tug.o moth.o way.o blob.o -lc -lgcc -o blob.elf
arm-none-eabi-objcopy -O binary -j .all blob.elf blob.bin; arm-none-eabi-size blob.elf; cat *.su | sort -t'	' -k2 -n -r | head -3
