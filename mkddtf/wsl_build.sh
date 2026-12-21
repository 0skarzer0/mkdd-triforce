#!/bin/bash
# Compila el modulo en un chroot de devkitPro dentro de WSL (sudo bash wsl_build.sh). R = raiz del chroot.
set -e
R=${R:-/root/dkp-root}
S=$(cd "$(dirname "$0")" && pwd)
mkdir -p $R/root/src/mkddtf
cp "$S"/{mkddtf.c,mkddtf.ld,build.sh} $R/root/src/mkddtf/
mountpoint -q $R/proc || mount -t proc proc $R/proc
chroot $R /usr/bin/env EXTRA="$EXTRA" /bin/bash /root/src/mkddtf/build.sh
cp $R/root/src/mkddtf/mkddtf.bin $R/root/src/mkddtf/mkddtf.elf $R/root/src/mkddtf/mkddtf.sym "$S"/
