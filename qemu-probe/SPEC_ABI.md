# NPA probe ABI — ascend/descend and services

Status: working freeze for qemu-probe. Not the final ISA encoding.

## Primitives (ISA)

| Primitive | Probe encoding | Registers |
|-----------|----------------|-----------|
| `descend(dcb, entry)` | custom-0 `0x0B` | `rs1=dcb`, `rs2=entry` (first); `rd`=status |
| `ascend(reason, x)` | `ecall` (alias) | see below |
| `reap(dcb)` | `ecall` (probe) | EID/FID below |

Hardware return point after `descend` is **Context** (resume), not a
Spec field. `entry` is the first-PC argument only (NPA I3/I18).

## reason (ascend)

| value | name | meaning |
|------:|------|---------|
| 0 | SERVICE | request parent service |
| 1 | RESULT | normal completion, resumable |
| 2 | EXCEPTION | sync exception report |
| 3 | EXIT | domain finished; not resumable |

## EID / FID (ecall carrier)

**EID** = `0x4E504100` (“NPA”)

| FID | call | a0 | a1 | a2 | a3 | a4 | a5 |
|----:|------|----|----|----|----|----|-----|
| 0 | descend | dcb | entry | — | — | — | — |
| 1 | ascend | reason | x (svc) | arg0 | arg1 | arg2 | — |
| 2 | reap | dcb | — | — | — | — | — |

Return **a0** = status (`0` ok, negative error), **a1** = service value.

## ascend(SERVICE, x) — service ABI

When `reason == SERVICE`, `x` is the **service number** and `arg0..arg2`
are service arguments (RISC-V: `a2`–`a4`).

| svc | name | arg0 | arg1 | ret a1 |
|----:|------|------|------|--------|
| 0 | NOP | — | — | 0 |
| 1 | PUTC | char | — | 0 |
| 2 | WRITE | nbyte | buf | nbyte |
| 3 | READ | nbyte | buf | nread (0) |
| 4 | SET_TIMER | stime | — | 0 |
| 5 | IPI | hart | — | 0 |
| 6 | SHUTDOWN | — | — | — |
| 7 | TIME | — | — | mtime |
| 8 | PROBE | svc | — | 1 if present |

Unknown svc: `a0 = -2` (ENOSVC).

## SBI compatibility (x encoding)

Linux SBI `ecall` is **not** a second primitive. It is an **x encoding**
of `ascend(SERVICE, x)` while the guest still speaks SBI. The parent
maps it to the same service table:

| SBI | EID | FID | → NPA svc |
|-----|-----|-----|-----------|
| legacy putchar | `0x01` | 0 | PUTC |
| DBCN write | `0x4442434E` | 0 | WRITE |
| DBCN read | `0x4442434E` | 1 | READ |
| DBCN write_byte | `0x4442434E` | 2 | PUTC |
| TIME set_timer | `0x54494D45` | 0 | SET_TIMER |
| SRST | `0x53525354` | 0 | SHUTDOWN |
| base get_spec / impl / version | `0x10` | 0/1/2 | PROBE-ish (compat) |
| base probe_extension | `0x10` | 3 | PROBE (compat eid) |

After a native NPA guest exists, drop the SBI map and call
`ecall` with EID `0x4E504100`, FID `1`, `a1=svc`.

## Semantics (must match SPEC_NPA_CORE)

### descend(dcb)

1. Validate `sz` and alignment.
2. lifecycle: FREE→first (`PC←entry`), LIVE→resume, TERM→fail.
3. Parent resume = after `descend` (Context).
4. Privilege / address view from DCB `ipa`/`ptb` (not “always depriv”).

### ascend(reason, x)

1. Save child Context.
2. Land in **parent service/exception entry** (`npa_parent_exc`).
3. `reason==EXIT` → child TERM; parent `child` cleared.
4. `reason/x` delivered as above (probe: trap frame a0–a5).

### reap(dcb)

Parent/root only; TERM→FREE; clear `child` link.

## Error codes (a0)

| code | name |
|-----:|------|
| 0 | OK |
| -1 | EBADDCB |
| -2 | ETERM / ENOSVC |
| -3 | ENOROOT |
| -4 | ENOTCHILD |
| -5 | EPERM |

## Probe vs hardware

Implementation of NPA semantics for QEMU/firmware bring-up.
Final encoding may change; I1–I20 must hold.
