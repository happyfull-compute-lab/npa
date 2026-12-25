/* Native NPA guest — ascend(SERVICE, x) only. See SPEC_ABI.md.
 * EID=0x4E504100 FID=1: a0=reason, a1=svc, a2..a4=args.
 */
	.section .text._start, "ax", @progbits
	.globl _start
	.align 2
_start:
	lla	sp, stack_top

	/* WRITE(2, banner) */
	li	a7, 0x4E504100
	li	a6, 1			/* FID ascend */
	li	a0, 0			/* SERVICE */
	li	a1, 2			/* NPA_SVC_WRITE */
	li	a2, 17
	lla	a3, banner
	ecall

	/* PUTC('!') + PUTC('\n') */
	li	a7, 0x4E504100
	li	a6, 1
	li	a0, 0
	li	a1, 1			/* PUTC */
	li	a2, '!'
	ecall
	li	a7, 0x4E504100
	li	a6, 1
	li	a0, 0
	li	a1, 1
	li	a2, '\n'
	ecall

	/* PROBE(SET_TIMER) */
	li	a7, 0x4E504100
	li	a6, 1
	li	a0, 0
	li	a1, 8			/* PROBE */
	li	a2, 4			/* SET_TIMER */
	ecall
	/* a0=err a1=val — expect a1==1 */

	/* SET_TIMER(mtime+100000) */
	li	a7, 0x4E504100
	li	a6, 1
	li	a0, 0
	li	a1, 4			/* SET_TIMER */
	li	t0, 0x2000bff8		/* CLINT mtime */
	ld	a2, 0(t0)
	li	t1, 100000
	add	a2, a2, t1
	ecall

	/* WRITE(crlf) done */
	li	a7, 0x4E504100
	li	a6, 1
	li	a0, 0
	li	a1, 2
	li	a2, 17
	lla	a3, done
	ecall

	/* SHUTDOWN */
	li	a7, 0x4E504100
	li	a6, 1
	li	a0, 0
	li	a1, 6			/* SHUTDOWN */
	ecall
1:	j	1b

	.section .rodata
banner:	.asciz	"NPA native guest\n"
	.equ	banner_len, 17
done:	.asciz	"native ascend OK\n"
	.equ	done_len, 17

	.section .bss
	.align 4
	.space 4096
stack_top:
