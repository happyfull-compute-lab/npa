# NPA QEMU Probe — Status

> Updated after Linux boot on NPA-native QEMU (single hart, root firmware).

## Active repositories

| Repo | Remote | Role | State |
|------|--------|------|-------|
| `npa` | `happyfull-compute-lab/npa` | Research notes, model probes, qemu-probe | `main` pushed |
| `npa-spec` | `happyfull-compute-lab/npa-spec` | Official Sphinx spec v0.3 | `main` pushed |
| `qemu-npa` | `happyfull-compute-lab/qemu` branch `npa` | QEMU v10.2.4 + NPA patches | 9 commits on `npa` |
| `rpa-paper`, `rpa-pysim`, `academic` | various | Legacy research trail | frozen |

## Completed

1. **DCB-derived privilege** — `helper_npa_descend` reads `ipa`/`ptb` via
   `cpu_ldl_mmu`; nonzero → S-mode (`qemu-npa@c1d0b83`).
2. **Linux on NPA QEMU** — root firmware → `descend` → Linux 6.12.27 →
   Buildroot login on `ttyS0`. Script: `qemu-probe/run-linux.sh`.
3. **qemu-npa published** — NPA commits on GitHub `npa` branch; upstream
   `stable-10.2` branches untouched on the fork.

### Linux boot fixes (task 2 closed)

| Symptom | Root cause | Fix |
|---------|------------|-----|
| `memset` fault `0xff1bfffffebfc000` | trap entry clobbered t0/t1 before save | `mscratch` bootstrap |
| Hang after SBI probes | `descend` used a0/a1 as dcb/entry; Linux wants hartid/dtb | descend ops on t0/t1 |
| Banner loop | DBCN write returned 0 bytes | return `num` |
| Timer one-shot / STIP storm | `mideleg` wrong | `0x222`, clear STIP on set_timer |
| Userspace SIGTRAP | U-ecall (syscall) hit M-mode SBI handler | `medeleg=0xf1ff` |
| No userspace console | cpio `/dev/console` regular file, uid 1001 | char-dev `c 5 1`, uid 0 |
| `cbo.zero` / `stimecmp` #UD | DTB advertised unimplemented TCG ISA | strip zicboz/zicbom/sstc |

## Open

- **ascend is bookkeeping + ecall carrier** — `do_interrupt` records
  child→parent on ecall; parent vector still M-mode `mtvec`.
  Explicit `ascend(SERVICE)` ABI for SBI is next.
- **NPA field roles** — `npa_exc` is **child local** exc (edel=1),
  not parent entry. Do not point it at root `mtvec` or S-mode traps
  skip Linux `stvec`. Parent service entry needs its own field.
- **Remove stvec/mtvec fallback** — requires Linux DCB `edel=1` and
  `exc=stvec` (child self-traps) plus a parent service entry.
- **NPA routing fallback** — `stvec`/`mtvec` still used when NPA fields unset.
- **Topology** — DESIGN.md 3-hart hyp/vmA/vmB not started; current probe is
  single-hart root→Linux.
- **Rootfs packaging** — Buildroot cpio must be repacked (uid 0, device
  nodes); `images/rootfs-npa.cpio` is the working image.
- **DBCN vs 8250** — earlycon uses SBI DBCN; runtime console is `ttyS0`.
- **QEMU tree hygiene** — NPA patches live on `npa` branch; consider
  rebase/series cleanup before upstream-facing work.

## How to boot

```sh
cd qemu-probe
./run-linux.sh
# login: root
```

Requires: `qemu-npa` build at
`/home/dev/git/qemu-npa/build/qemu-system-riscv64`, Buildroot images under
`images/buildroot-2025.02.19/output/images/`.

---

Signature: **Arthur Dev**
