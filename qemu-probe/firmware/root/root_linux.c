#include <stdint.h>
#define UART0 0x10000000UL
#define LINUX_ENTRY 0x80200000UL

static volatile uint64_t trap_n;
static volatile uint64_t saved_sp;
static const int verbose;
char trap_stack[4096] __attribute__((aligned(16)));

/*
 * DCB Spec Field (10 x u32): sz,id,edel,exc,irq,ipa,ptb,child,sec,rsv.
 * ipa/ptb nonzero → S-mode (RISC-V priv mapping for Linux).
 * edel=1: child manages exceptions via stvec (NPA local exc).
 * Impdef 0x28: parent service entry (ascend target) — not Spec entry.
 */
struct {
	uint32_t spec[10];
	uint64_t parent_exc;
} linux_dcb __attribute__((aligned(8))) = {
	.spec = { 40, 1, 1, 0, 0, 1, 1, 0, 0, 0 },
	.parent_exc = 0,
};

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

/* NPA ascend(SERVICE, x) — see SPEC_ABI.md. reason=SERVICE (0). */
enum {
	NPA_REASON_SERVICE = 0,
	NPA_REASON_RESULT = 1,
	NPA_REASON_EXCEPTION = 2,
	NPA_REASON_EXIT = 3,
};
enum {
	NPA_SVC_NOP = 0,
	NPA_SVC_PUTC = 1,
	NPA_SVC_WRITE = 2,
	NPA_SVC_READ = 3,
	NPA_SVC_SET_TIMER = 4,
	NPA_SVC_IPI = 5,
	NPA_SVC_SHUTDOWN = 6,
	NPA_SVC_TIME = 7,
	NPA_SVC_PROBE = 8,
	NPA_EID = 0x4E504100UL,
	NPA_FID_DESCEND = 0,
	NPA_FID_ASCEND = 1,
	NPA_FID_REAP = 2,
};

static uint64_t npa_service(struct tf *f, uint64_t svc, uint64_t a0,
			    uint64_t a1)
{
	volatile uint8_t *u = (void *)UART0;
	switch (svc) {
	case NPA_SVC_NOP:
		return 0;
	case NPA_SVC_PUTC:
		*u = (uint8_t)a0;
		return 0;
	case NPA_SVC_WRITE: {
		uint64_t n = a0, addr = a1;
		for (uint64_t i = 0; i < n; i++)
			*u = *(volatile uint8_t *)(addr + i);
		return n;
	}
	case NPA_SVC_READ:
		return 0;
	case NPA_SVC_SET_TIMER: {
		volatile uint64_t *mt = (void *)0x2004000UL;
		*mt = a0;
		asm volatile("csrc mip, %0" :: "r"(1UL << 5));
		return 0;
	}
	case NPA_SVC_IPI:
		return 0;
	case NPA_SVC_SHUTDOWN:
		uputs("SHUTDOWN\n");
		for (;;)
			asm volatile("wfi");
	case NPA_SVC_TIME: {
		volatile uint64_t *mt = (void *)0x2000bff8UL;
		return *mt;
	}
	case NPA_SVC_PROBE:
		return 1;
	default:
		return (uint64_t)-2;
	}
}

void npa_c_handler(struct tf *f, uint64_t mcause, uint64_t mepc)
{
	if (verbose) {
		uputs("H c="); uhex(mcause); uputs(" pc="); uhex(mepc); uputs("\n");
	}
	if (mcause >> 63) {
		uint64_t code = mcause & 0xff;
		if (code == 7) {
			volatile uint64_t *mt = (volatile uint64_t *)0x2004000UL;
			*mt = 0xffffffffffffffffULL;
			asm volatile("csrs mip, %0" :: "r"(1UL << 5));
		}
		asm volatile("csrw mepc, %0" :: "r"(mepc));
		return;
	}
	unsigned long c = mcause & 0xff;
	if (c == 8 || c == 9 || c == 11) {
		/* NPA ascend — reason SERVICE. x is either native
		 * (EID 0x4E504100, FID ascend, a1=svc) or SBI x-encoding. */
		uint64_t err = 0, val = 0;
		uint64_t eid = f->a7, fid = f->a6;
		uint64_t reason = f->a0, svc = 0, arg0 = 0, arg1 = 0;
		if (eid == NPA_EID && fid == NPA_FID_ASCEND) {
			reason = f->a0;
			svc = f->a1;
			arg0 = f->a2;
			arg1 = f->a3;
		} else if (eid == NPA_EID && fid == NPA_FID_DESCEND) {
			err = (uint64_t)-3;
			goto sbi_out;
		} else {
			/* SBI x-encoding → NPA service table */
			reason = NPA_REASON_SERVICE;
			if (eid == 0x01UL) {
				svc = NPA_SVC_PUTC;
				arg0 = f->a0;
			} else if (eid == 0x4442434EUL) {
				if (fid == 0) {
					svc = NPA_SVC_WRITE;
					arg0 = f->a0;
					arg1 = f->a1;
				} else if (fid == 1) {
					svc = NPA_SVC_READ;
				} else {
					svc = NPA_SVC_PUTC;
					arg0 = f->a0;
				}
			} else if (eid == 0x54494D45UL) {
				svc = NPA_SVC_SET_TIMER;
				arg0 = f->a0;
			} else if (eid == 0x53525354UL) {
				svc = NPA_SVC_SHUTDOWN;
			} else if (eid == 0x735049UL || eid == 0x52464E43UL) {
				svc = NPA_SVC_NOP;
			} else if (eid == 0x10UL) {
				/* SBI base: keep Linux bring-up compat */
				svc = NPA_SVC_PROBE;
				arg0 = f->a0;
				if (fid == 0)
					val = 0x02000000UL;
				else if (fid == 1)
					val = 0x4E5041UL;
				else if (fid == 3) {
					uint32_t ext = (uint32_t)f->a0;
					val = (ext == 0x54494D45UL ||
					       ext == 0x735049UL ||
					       ext == 0x52464E43UL ||
					       ext == 0x53525354UL ||
					       ext == 0x4442434EUL);
				} else {
					val = 0;
				}
				goto sbi_out;
			} else {
				uputs("UNKNOWN eid="); uhex(eid); uputs("\n");
				err = (uint64_t)-2;
				goto sbi_out;
			}
		}
		if (reason == NPA_REASON_EXIT) {
			uputs("EXIT\n");
			for (;;)
				asm volatile("wfi");
		}
		val = npa_service(f, svc, arg0, arg1);
		if (val == (uint64_t)-2)
			err = (uint64_t)-2;
	sbi_out:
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

__attribute__((aligned(4), naked)) void npa_trap_entry(void)
{
	/*
	 * Bootstrap without losing any GPR: swap guest t0 into mscratch,
	 * save guest sp to saved_sp, switch to trap stack, then recover t0.
	 */
	asm volatile(
		"csrrw t0, mscratch, t0\n"
		"la t0, saved_sp\n"
		"sd sp, 0(t0)\n"
		"lla sp, trap_stack\n"
		"addi sp, sp, 2047\n"
		"addi sp, sp, 2047\n"
		"addi sp, sp, -254\n"
		"csrr t0, mscratch\n"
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
		"sd gp, 232(sp)\n"
		"sd tp, 240(sp)\n"
		"mv a0, sp\n"
		"csrr a1, mcause\n"
		"csrr a2, mepc\n"
		"jal ra, npa_c_handler\n"
		"ld ra, 0(sp)\n"
		"ld t0, 8(sp)\n"
		"ld t1, 16(sp)\n"
		"ld t2, 24(sp)\n"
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
		"ld gp, 232(sp)\n"
		"ld tp, 240(sp)\n"
		"la t0, saved_sp\n"
		"ld sp, 0(t0)\n"
		"csrr t0, mscratch\n"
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
	/* Delegate faults + U-mode ecall (syscalls) to S-mode.
	 * S-mode ecall (cause 9) stays in M-mode as SBI/ascend. */
	asm volatile("csrw medeleg, %0" :: "r"(0xf1ffUL));
	/* Delegate S-mode IRQs (SSIP/STIP/SEIP); keep MTIP in M-mode */
	asm volatile("csrw mideleg, %0" :: "r"(0x222UL));
	asm volatile("csrw satp, zero");
	/* allow S-mode cycle/instret/time */
	asm volatile("csrw mcounteren, %0" :: "r"(0x7UL));
	asm volatile("csrw scounteren, %0" :: "r"(0x7UL));
	/* enable timer + software interrupts: SSIE|MSIE|STIE|MTIE */
	asm volatile("csrw mie, %0" :: "r"(0xAAUL));
	linux_dcb.parent_exc = (uint64_t)npa_trap_entry;
	uputs("B linux\n");

	uputs("C before-descend\n");
	/*
	 * descend(rs1=dcb, rs2=entry) — instruction operands use t0/t1
	 * so a0/a1 already hold the Linux boot ABI (hartid, dtb) when
	 * we land at LINUX_ENTRY. The helper switches PC to entry and
	 * derives priv from DCB ipa/ptb.
	 */
	asm volatile(
		"la t0, linux_dcb\n\t"
		"li t1, %0\n\t"
		"mv a0, %1\n\t"
		"mv a1, %2\n\t"
		".balign 4\n\t"
		".word 0x0062800B\n"
		:
		: "i"(LINUX_ENTRY), "r"(hartid), "r"(dtb)
		: "a0", "a1", "t0", "t1", "memory"
	);

	/* not reached: descend switches PC to LINUX_ENTRY */
	for (;;)
		asm volatile("wfi");
}

__attribute__((section(".text._start"), naked)) void _start(void)
{
	asm volatile("lla sp, _stack_top\n j main");
}
