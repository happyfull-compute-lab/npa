#!/bin/sh
# Copy NPA service stub over Linux SBI ecall and rebuild Image.
set -e
SRC=$(cd "$(dirname "$0")" && pwd)
KVER=${KVER:-6.12.27}
BR=${BR:-/home/dev/git/npa/qemu-probe/images/buildroot-2025.02.19}
K=$BR/output/build/linux-$KVER
export PATH=$BR/output/host/bin:$PATH
cp "$SRC/sbi_ecall.c" "$K/arch/riscv/kernel/sbi_ecall.c"
cd "$K"
make ARCH=riscv CROSS_COMPILE=riscv64-buildroot-linux-gnu- -j"$(nproc)" Image
cp arch/riscv/boot/Image "$BR/output/images/Image"
echo "Image updated"
