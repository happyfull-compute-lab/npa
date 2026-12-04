#include <stdint.h>
#define UART0 0x10000000UL
#define LINUX_ENTRY 0x80200000UL

static volatile uint64_t trap_n;
char trap_stack[4096] __attribute__((aligned(16)));

static void uputs(const char *s)
{
	volatile uint8_t *u = (void *)UART0;
	while (*s) {
		if (*s == 10)
			*u = 13;
		*u = (uint8_t)*s++;
	}
}

static void uhex(uint64_t v)
{
	static const char *h = "0123456789abcdef";
	uputs("0x");
	for (int i = 60; i >= 0; i -= 4) {
		volatile uint8_t *u = (void *)UART0;
		*u = h[(v >> i) & 0xf];
	}
}

struct tf {
	uint64_t ra, t0, t1, t2, t3, t4, t5, t6;      /* 0-56 */
	uint64_t s0, s1, s2, s3, s4, s5, s6, s7;      /* 64-120 */
	uint64_t s8, s9, s10, s11;                    /* 128-152 */
	uint64_t a0, a1, a2, a3, a4, a5, a6, a7;      /* 160-216 */
};

void npa_c_handler(struct tf *f, uint64_t mcause, uint64_t mepc)
{
	uputs("H c="); uhex(mcause & 0xff); uputs(" pc="); uhex(mepc); uputs("\n");
	{ uint64_t ms; asm volatile("csrr %0, mstatus" : "=r"(ms)); uputs(" mstat="); uhex(ms); uputs("\n"); }
	if ((mcause & 0xff) == 7 || (mcause >> 63)) {
		/* timer irq: clear mip.STIP, let S-mode handle */
		volatile uint64_t *mt = (volatile uint64_t *)0x2004000UL;
		*mt = 0xffffffffffffffffULL;
		asm volatile("csrs mip, %0" :: "r"(1UL << 5));
		asm volatile("csrw mepc, %0" :: "r"(mepc));
		return;
	}
	unsigned long c = mcause & 0xff;
	if (c == 8 || c == 9 || c == 11) {
		uint64_t err = 0, val = 0;
		uint64_t eid = f->a7, fid = f->a6;
		uputs("S");
		uhex(eid);
		uputs(" f");
		uhex(fid);
		uputs(" a0="); uhex(f->a0);
		{
			uint64_t ms;
			asm volatile("csrr %0, mstatus" : "=r"(ms));
			uputs(" MPP=");
			uhex((ms >> 11) & 3);
		}
		uputs("\n");
		if (eid == 0x01UL || eid == 0x4442434EUL) {
			volatile uint8_t *u = (void *)UART0;
			*u = (uint8_t)f->a0;
		} else if (eid == 0x10UL) {
			if (fid == 0)
				val = 0x02000000UL;
			else if (fid == 1)
				val = 0x4E5041UL;
			else if (fid == 3) {
				if (f->a0 == 0x54494D45UL || f->a0 == 0x735049UL ||
				    f->a0 == 0x52464E43UL)
					val = 1;
			} else {
				val = 0;
			}
		} else if (eid == 0x54494D45UL) {
			/* set_timer: program CLINT mtimecmp */
			volatile uint64_t *mt = (void *)0x2004000UL;
			*mt = f->a0;
			val = 0;
		} else if (eid == 0x735049UL || eid == 0x52464E43UL) {
			val = 0;
		} else if (eid == 0x53525354UL) {
			uputs("SRST\n");
			for (;;)
				asm volatile("wfi");
		} else {
			uputs("UNKNOWN eid="); uhex(eid); uputs("\n");
			err = (uint64_t)-2;
		}
		f->a0 = err;
		f->a1 = val;
		asm volatile("csrw mepc, %0" :: "r"(mepc + 4));
		return;
	}
	if (c == 7 || (mcause >> 63)) {
		/* timer irq: clear mip.STIP via setting mtimecmp far */
		volatile uint64_t *mt = (void *)0x2004000UL;
		*mt = 0xffffffffffffffffULL;
		/* set STIP so S-mode sees timer irq */
		asm volatile("csrs mip, %0" :: "r"(1UL << 5));
		asm volatile("csrw mepc, %0" :: "r"(mepc));
		return;
	}
	uputs("trap c=");
	{
		uint64_t ms;
		asm volatile("csrr %0, mstatus" : "=r"(ms));
		uputs(" MPP="); uhex((ms >> 11) & 3);
	}
	{
		uint64_t ms;
		asm volatile("csrr %0, mstatus" : "=r"(ms));
		uputs(" mstat="); uhex(ms);
	}
	{
		uint64_t pc;
		asm volatile("csrr %0, mepc" : "=r"(pc));
		uputs(" mepc="); uhex(pc);
	}
	uhex(c);
	uputs(" pc=");
	uhex(mepc);
	{
		uint64_t bad;
		asm volatile("csrr %0, mtval" : "=r"(bad));
		uputs(" bad=");
		uhex(bad);
	}
	{
		uint64_t sp;
		asm volatile("csrr %0, satp" : "=r"(sp));
		uputs(" satp=");
		uhex(sp);
	}
	uputs(" n=");
	uhex(trap_n);
	uputs(" HALT\n");
	for (;;)
		asm volatile("wfi");
}

__attribute__((aligned(4))) void npa_trap_entry(void)
{
	asm volatile(
		"li t0, 0x10000000\n"
		"li t1, 84\n"
		"sb t1, 0(t0)\n"
		"mv t2, sp\n"
		"lla sp, trap_stack\n"
		"li t3, 4096\n"
		"add sp, sp, t3\n"
		"addi sp, sp, -256\n"
		"sd t2, 224(sp)\n"
		"sd ra, 0(sp)\n"
		"sd t0, 8(sp)\n"
		"sd t1, 16(sp)\n"
		"sd t2, 24(sp)\n"
		"sd t3, 32(sp)\n"
		"sd t4, 40(sp)\n"
		"sd t5, 48(sp)\n"
		"sd t6, 56(sp)\n"
		"sd s0, 64(sp)\n"
		"sd s1, 72(sp)\n"
		"sd s2, 80(sp)\n"
		"sd s3, 88(sp)\n"
		"sd s4, 96(sp)\n"
		"sd s5, 104(sp)\n"
		"sd s6, 112(sp)\n"
		"sd s7, 120(sp)\n"
		"sd s8, 128(sp)\n"
		"sd s9, 136(sp)\n"
		"sd s10, 144(sp)\n"
		"sd s11, 152(sp)\n"
		"sd a0, 160(sp)\n"
		"sd a1, 168(sp)\n"
		"sd a2, 176(sp)\n"
		"sd a3, 184(sp)\n"
		"sd a4, 192(sp)\n"
		"sd a5, 200(sp)\n"
		"sd a6, 208(sp)\n"
		"sd a7, 216(sp)\n"
		"la t0, trap_n\n"
		"ld t1, 0(t0)\n"
		"addi t1, t1, 1\n"
		"sd t1, 0(t0)\n"
		"mv a0, sp\n"
		"csrr a1, mcause\n"
		"csrr a2, mepc\n"
		"jal ra, npa_c_handler\n"
		"ld ra, 0(sp)\n"
		"ld t0, 8(sp)\n"
		"ld t1, 16(sp)\n"
		"ld t3, 32(sp)\n"
		"ld t4, 40(sp)\n"
		"ld t5, 48(sp)\n"
		"ld t6, 56(sp)\n"
		"ld s0, 64(sp)\n"
		"ld s1, 72(sp)\n"
		"ld s2, 80(sp)\n"
		"ld s3, 88(sp)\n"
		"ld s4, 96(sp)\n"
		"ld s5, 104(sp)\n"
		"ld s6, 112(sp)\n"
		"ld s7, 120(sp)\n"
		"ld s8, 128(sp)\n"
		"ld s9, 136(sp)\n"
		"ld s10, 144(sp)\n"
		"ld s11, 152(sp)\n"
		"ld a0, 160(sp)\n"
		"ld a1, 168(sp)\n"
		"ld a2, 176(sp)\n"
		"ld a3, 184(sp)\n"
		"ld a4, 192(sp)\n"
		"ld a5, 200(sp)\n"
		"ld a6, 208(sp)\n"
		"ld a7, 216(sp)\n"
		"ld t2, 24(sp)\n"
		"ld sp, 224(sp)\n"
		"mret\n"
	);
}

void main(unsigned long hartid, unsigned long dtb)
{
	uint64_t t = (uint64_t)npa_trap_entry;
	uputs("A mtvec\n");
	asm volatile("csrw mtvec, %0" :: "r"(t));
	asm volatile("csrw pmpaddr0, %0" :: "r"(~0UL >> 10));
	asm volatile("csrw pmpcfg0, %0" :: "r"(0x1FUL));
	asm volatile("csrw medeleg, %0" :: "r"(0xf0ffUL)); /* NPA: impl fallback only */
	asm volatile("csrw mideleg, %0" :: "r"(0xffffUL));
	asm volatile("csrw satp, zero");
	/* allow S-mode cycle/instret/time */
	asm volatile("csrw mcounteren, %0" :: "r"(0x7UL));
	asm volatile("csrw scounteren, %0" :: "r"(0x7UL));
	uputs("B linux\n");

	uputs("C before-descend\n");
	/* NPA: descend(dcb, entry) via custom-0 */
	asm volatile(
		"mv a0, %0\n\t"
		"mv a1, %1\n\t"
		".balign 4\n\t"
		".word 0x00B5000B\n"
		:
		: "r"(dtb), "r"((unsigned long)LINUX_ENTRY)
		: "a0", "a1", "memory"
	);

uputs("D after-descend\n");
	asm volatile("mv a0, %0" :: "r"(hartid));
	asm volatile("mv a1, %0" :: "r"(dtb));
	asm volatile("csrw mepc, %0" :: "r"(LINUX_ENTRY));
	uint64_t s;
	asm volatile("csrr %0, mstatus" : "=r"(s));
	s &= ~(3UL << 11);
	s |= (1UL << 11);
	s |= (1UL << 3);
	asm volatile("csrw mstatus, %0" :: "r"(s));
	{
		uint64_t ms;
		asm volatile("csrr %0, mstatus" : "=r"(ms));
		uputs("before-mret mstatus="); uhex(ms); uputs("\n");
	}
	asm volatile("mret");
	for (;;)
		asm volatile("wfi");
}

__attribute__((section(".text._start"), naked)) void _start(void)
{
	asm volatile("lla sp, _stack_top\n j main");
}
