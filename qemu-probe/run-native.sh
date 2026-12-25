#!/bin/sh
# Boot root firmware + native NPA guest (no SBI).
set -e
ROOT=$(cd "$(dirname "$0")" && pwd)
QEMU=${QEMU:-/home/dev/git/qemu-npa/build/qemu-system-riscv64}
DTB=${DTB:-/tmp/virt.dtb}
if [ ! -f "$DTB" ]; then
	"$QEMU" -machine virt,dumpdtb="$DTB" -smp 1 -m 256M -nographic >/dev/null 2>&1 || true
fi
exec "$QEMU" \
	-machine virt -smp 1 -m 256M -bios none \
	-kernel "$ROOT/images/root.elf" \
	-device loader,file="$ROOT/firmware/npa_guest/guest.bin",addr=0x80200000 \
	-dtb "$DTB" \
	-nographic -serial mon:stdio
