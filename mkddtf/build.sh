#!/bin/bash
set -e
B=/opt/devkitpro/devkitPPC/bin/powerpc-eabi
cd "$(dirname "$0")"
$B-gcc -Os -mcpu=750 -meabi -mhard-float -G0 -mno-sdata -ffreestanding -fno-builtin -nostdlib -Wall $EXTRA \
  -Wl,-T,mkddtf.ld -Wl,--no-warn-rwx-segments -o mkddtf.elf mkddtf.c -lgcc
$B-objcopy -O binary -j .all mkddtf.elf mkddtf.bin
$B-nm mkddtf.elf | grep -E ' (tf_|T )' > mkddtf.sym
cat mkddtf.sym
ls -l mkddtf.bin
