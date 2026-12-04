#!/bin/sh
# Boot Linux on NPA-native QEMU (root firmware + descend).
# Usage: ./run-linux.sh
set -e
ROOT=$(cd "$(dirname "$0")" && pwd)
QEMU=${QEMU:-/home/dev/git/qemu-npa/build/qemu-system-riscv64}
BR=$ROOT/images/buildroot-2025.02.19/output
IMG=$ROOT/images
DTB=${DTB:-$IMG/virt-npa.dtb}

if [ ! -f "$DTB" ]; then
	"$QEMU" -machine virt,dumpdtb="$DTB" -smp 1 -m 256M -nographic >/dev/null 2>&1 || true
fi

# Strip TCG-unimplemented extensions from the dumped DTB.
# zicboz/zicbom/sstc cause illegal-instruction oopses under TCG.
DTC=$BR/host/bin/dtc
if [ -x "$DTC" ] && [ -f "$DTB" ]; then
	"$DTC" -I dtb -O dts "$DTB" 2>/dev/null | sed \
		-e 's/_zicboz//g' -e 's/_zicbom//g' -e 's/_zicbop//g' \
		-e 's/_sstc//g' -e 's/_zic64b//g' \
		-e '/cboz-block-size/d' -e '/cbom-block-size/d' -e '/cbop-block-size/d' \
		> /tmp/virt-npa.dts
	"$DTC" -I dts -O dtb /tmp/virt-npa.dts -o "$DTB" 2>/dev/null
fi

exec "$QEMU" \
	-machine virt -smp 1 -m 256M \
	-bios none \
	-kernel "$IMG/root.elf" \
	-device loader,file="$BR/images/Image",addr=0x80200000 \
	-initrd "$IMG/rootfs-npa.cpio" \
	-dtb "$DTB" \
	-append "earlycon=sbi console=ttyS0 root=/dev/ram0 rdinit=/sbin/init" \
	-nographic -serial mon:stdio
