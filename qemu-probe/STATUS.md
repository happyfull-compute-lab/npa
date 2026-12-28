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

- **Parent service entry** — `npa_parent_exc` from DCB Impdef 0x28;
  ascend/ecall uses it (not mtvec). Timer/other M traps still `mtvec`.
- **edel=1 child exc** — `write_stvec` mirrors into `npa_exc`;
  S-traps use `npa_exc` when edel=1. DCB `exc` word still unused.
- **Native guest green** — `firmware/npa_guest` uses EID 0x4E504100
  FID 1; `run-native.sh`. SBI map **removed** (NON-NPA ecall → -2).
- **Linux NPA stub in-tree** — `linux-npa/sbi_ecall.c` maps SBI→
  ascend(SERVICE); `apply-sbi-stub.sh`. Linux login re-verified.
  Stock SBI ecall still rejected by firmware.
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

- **Thin NPA in QEMU** — parent_dcb@0x28 / exc@0x30; PA DCB access;
  ascend keeps current_dcb (mret resume); entry=0 domain-only.
