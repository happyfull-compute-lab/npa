// SPDX-License-Identifier: GPL-2.0
/* NPA service stub: translate Linux SBI calls to ascend(SERVICE, x).
 * See qemu-probe/SPEC_ABI.md. Firmware rejects raw SBI ecall.
 */
#include <asm/sbi.h>
#define CREATE_TRACE_POINTS
#include <asm/trace.h>

#define NPA_EID		0x4E504100UL
#define NPA_FID_ASCEND	1
#define NPA_REASON_SERVICE 0

#define NPA_SVC_PUTC	1
#define NPA_SVC_WRITE	2
#define NPA_SVC_READ	3
#define NPA_SVC_SET_TIMER 4
#define NPA_SVC_IPI	5
#define NPA_SVC_SHUTDOWN 6
#define NPA_SVC_TIME	7
#define NPA_SVC_PROBE	8

static struct sbiret npa_svc(unsigned long svc, unsigned long a0,
			     unsigned long a1, unsigned long a2)
{
	struct sbiret ret;
	register uintptr_t r0 asm("a0") = NPA_REASON_SERVICE;
	register uintptr_t r1 asm("a1") = svc;
	register uintptr_t r2 asm("a2") = a0;
	register uintptr_t r3 asm("a3") = a1;
	register uintptr_t r4 asm("a4") = a2;
	register uintptr_t r6 asm("a6") = NPA_FID_ASCEND;
	register uintptr_t r7 asm("a7") = NPA_EID;
	asm volatile("ecall"
		     : "+r"(r0), "+r"(r1)
		     : "r"(r2), "r"(r3), "r"(r4), "r"(r6), "r"(r7)
		     : "memory");
	ret.error = (long)r0;
	ret.value = (long)r1;
	return ret;
}

long __sbi_base_ecall(int fid)
{
	struct sbiret ret;

	ret = sbi_ecall(SBI_EXT_BASE, fid, 0, 0, 0, 0, 0, 0);
	if (!ret.error)
		return ret.value;
	else
		return sbi_err_map_linux_errno(ret.error);
}
EXPORT_SYMBOL(__sbi_base_ecall);

struct sbiret __sbi_ecall(unsigned long arg0, unsigned long arg1,
			  unsigned long arg2, unsigned long arg3,
			  unsigned long arg4, unsigned long arg5,
			  int fid, int ext)
{
	struct sbiret ret = { 0, 0 };

	trace_sbi_call(ext, fid);

	switch (ext) {
	case 0x0: /* legacy set_timer */
	case SBI_EXT_TIME:
		ret = npa_svc(NPA_SVC_SET_TIMER, arg0, 0, 0);
		break;
	case 0x1: /* legacy putchar */
		ret = npa_svc(NPA_SVC_PUTC, arg0, 0, 0);
		break;
	case 0x2: /* legacy getchar */
		ret = npa_svc(NPA_SVC_READ, 1, arg0, 0);
		break;
	case 0x8: /* legacy shutdown */
	case SBI_EXT_SRST:
		ret = npa_svc(NPA_SVC_SHUTDOWN, 0, 0, 0);
		break;
	case 0x3: /* clear ipi */
	case 0x4: /* send ipi */
	case SBI_EXT_IPI:
		ret = npa_svc(NPA_SVC_IPI, arg0, 0, 0);
		break;
	case 0x5: /* remote fence.i */
	case 0x6: /* remote sfence.vma */
	case 0x7: /* remote sfence.vma asid */
	case SBI_EXT_RFENCE:
		asm volatile("fence.i" ::: "memory");
		break;
	case SBI_EXT_DBCN:
		if (fid == 0)
			ret = npa_svc(NPA_SVC_WRITE, arg0, arg1, 0);
		else if (fid == 1)
			ret = npa_svc(NPA_SVC_READ, arg0, arg1, 0);
		else
			ret = npa_svc(NPA_SVC_PUTC, arg0, 0, 0);
		break;
	case SBI_EXT_BASE:
		switch (fid) {
		case SBI_EXT_BASE_GET_SPEC_VERSION:
			ret.value = 0x02000000;
			break;
		case SBI_EXT_BASE_GET_IMP_ID:
			ret.value = 0x4E5041; /* "NPA" */
			break;
		case SBI_EXT_BASE_GET_IMP_VERSION:
			ret.value = 1;
			break;
		case SBI_EXT_BASE_PROBE_EXT: {
			unsigned long e = arg0;

			ret.value = (e == SBI_EXT_TIME || e == SBI_EXT_IPI ||
				     e == SBI_EXT_RFENCE || e == SBI_EXT_SRST ||
				     e == SBI_EXT_DBCN);
			break;
		}
		default:
			ret.value = 0;
			break;
		}
		break;
	case SBI_EXT_HSM:
		ret.error = -2;
		break;
	default:
		/* Unknown: probe via NPA PROBE, else fail soft. */
		if (fid == SBI_EXT_BASE_PROBE_EXT)
			ret.value = 0;
		else
			ret.error = -2;
		break;
	}

	trace_sbi_return(ext, ret.error, ret.value);
	return ret;
}
EXPORT_SYMBOL(__sbi_ecall);
