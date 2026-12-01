# NPA ↔ RISC-V 映射表（指令解释器以外全是 NPA）

> 原则：RISC-V 只提供 **decode/execute**。特权、异常、上下文、内存保护 = NPA。  
> 下表为实现映射（非 Spec 字段分裂）。

---

## 1. 控制转移

| NPA | RISC-V 侧（编码/执行） | 说明 |
|-----|------------------------|------|
| `descend(dcb)` | **自定义指令** custom-0 `0x0B` | 进入子域；权限随 DCB，不绑降特权 |
| `ascend(reason,x)` | **`ecall`（别名）** | 语义仍是 ascend，不是 SBI |
| 调用点续体 | 硬件/软件存 Context | 不靠 `ra` 双职；不写 DCB |
| first / resume | lifecycle FREE/LIVE/TERM | 软件无分支 |

---

## 2. 异常与事件路由

| 事件 | 旧 RISC-V | **NPA 路由** |
|------|-----------|----------------|
| 同步异常（页错/非法/权限） | `medeleg` + `stvec`/`mtvec` | 当前域 **`edel`/`exc`**；否则 `ascend(EXCEPTION)` |
| `ecall` | U/S/E → 对应 vector | **`ascend`**（父异常入口） |
| IRQ | `mideleg` + 对应 vector | 中断实例 `irq` handle → 约定入口 |
| Fault | 软件分类 | 软件判定后 `ascend(EXIT/EXCEPTION)` |

**无架构级** `medeleg` / `mideleg` / `stvec` / `mtvec` / `mstatus.MPP`。

---

## 3. 特权与模式

| 旧 | NPA |
|----|-----|
| M / S / U | **域树**；priv 由 DCB/域配置导出 |
| EL / Ring | 不存在（场景类比脚注） |
| `mret` / `sret` | **`descend` / `ascend`**（enter domain） |
| `satp` 页表 | **`ptb` + memory manager**（可映射 Sv39 walk） |
| PMP | **`ipa` 约束 + 权限表**（接口可借用 CSR 形） |

---

## 4. 上下文

| NPA | RISC-V/ISA |
|-----|------------|
| Context | GPR / PC / SP / flags（ISA 定义） |
| 保存时机 | `descend`/`ascend`/`exc`/IRQ |
| **不进 DCB** | 无 `saved_*`、无返回点进 Spec |

---

## 5. Linux 跑在 NPA 上（实现策略）

| Linux 以为 | 实现映射 |
|------------|----------|
| `stvec` trap 入口 | 该域 **`exc`**（或根服务路径） |
| SBI `ecall` | **`ascend(SERVICE,…)`** |
| 开 MMU / `satp` | memory manager 建 **`ptb` 链** |
| timer / IPI | 父域服务或 `irq` 实例（非 M-mode CSR 必需） |

---

## 6. QEMU 实现边界

| 层 | 改 | 不改 |
|----|----|------|
| `target/riscv` decode/exec | 保留 | — |
| `do_interrupt` / priv 委托 | **改为 NPA 域路由** | 不作架构真相 |
| PMP / satp walk | 可作 memory manager 后端 | 语义以 NPA 为准 |
| `ecall` helper | 转 **ascend** | 不当作 SBI |
