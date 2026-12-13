# Lab6 B：RR、系统调用迁移与阶段回归

陈铭宇（2412559），2026-12-13。实现基线为 `c3f16e0`；本轮对应用户授权的任务 1、2、3，不包含 FIFO、四策略基准和最终教师评分。

## 1. 本轮结果与边界

- RR 五个回调及 `default_sched_class` 已实现，类名为 `RR_scheduler`。
- 已恢复内核原有系统调用及分发，保留 Lab6 计时和设优先级接口；用户端使用固定 RV64 寄存器和显式五参数封装，补充 `sys_exec` 声明与包装。
- 本轮干净构建成功，10 项基础用户程序回归、2 项专项通过；全部运行使用真实 QEMU 和 RISC-V 用户代码。
- RR 边界与 COW 断言在临时源码副本注入，正式 A 框架及教师测试未被改写。
- 没有运行完整 `make grade`。C 的 Stride 仍未实现，教师注入同时要求 RR/Stride；本轮不能宣称 60/60。仓库原有 Lab5 报告和 130/130 与本轮结果无关。
- FIFO 和统一基准在后续任务 4 中已完成，见 [Challenge 报告](challenge1-scheduler-comparison.md)；本报告保留任务 1～3 的验证范围。总报告仍由 C 负责，未覆盖根目录 `report.md`。

## 2. RR 与框架的契约

实现位于 [default_sched.c](../../kern/schedule/default_sched.c)。题目标记为 `lab6 function2 2412559`。

| 回调 | 实现与边界 |
| --- | --- |
| `RR_init` | 初始化空链表、清计数、设置 `MAX_TIME_SLICE`，清斜堆根。教师模拟队列预先清零，因此不能只依赖公共 `sched_init` 设置时间片上限。 |
| `RR_enqueue` | 断言不是 idle、没有所属队列且节点为空；剩余时间片在 `1..max_time_slice` 时保留，否则补满；插入队尾，设置 `rq`，增加计数。 |
| `RR_dequeue` | 检查所属队列和计数；`list_del_init` 摘除并恢复空节点，清 `rq`，减少计数，允许后续重新入队。 |
| `RR_pick_next` | 空队列返回 `NULL`，非空返回队首。它不删除候选者，随后由公共框架调用 `dequeue`。 |
| `RR_proc_tick` | 正剩余值递减，到零设置 `need_resched`；零不会继续减成负数。它不直接调用 `schedule`。 |

`proc_list` 的 `list_link` 是全局登记节点；RR 使用独立的 `run_link`，不能混用。当前进程运行期间不留在等待 CPU 的队列中；只有它仍为 `PROC_RUNNABLE`，公共 `schedule` 才会重新入队。阻塞或僵尸不回队，idle 由框架排除。

### 与本组 Lab5 的函数对比

Lab5 的 `schedule` 扫描 `proc_list` 寻找可运行进程，时间配额由调度模块的共享 `ticks_left` 管理。Lab6 的公共框架先让仍可运行的旧进程回队，再调用当前调度类 `pick_next/dequeue`，时间片保存在各进程的 `time_slice`。保留旧的扫描方式会绕开 RR 的就绪顺序，也无法切换到 Stride 的斜堆策略。

单个就绪进程可能被再次选中，`runs` 会增加，但不一定真正切换。统计实际切换必须检查 `next != current`，不能直接把 `runs` 当作切换次数。

## 3. 系统调用迁移

实现位于 [内核分发](../../kern/syscall/syscall.c)、[用户封装](../../user/libs/syscall.c)和[用户声明](../../user/libs/syscall.h)。Lab5 的原作者标记保留，Lab6 适配另注明 B。

### 内核侧

恢复 `exit/fork/wait/exec/yield/kill/getpid/putc/pgdir` 的包装与 `syscall` 分发。调用号取自保存的 `a0`，五个参数取 `a1..a5`，返回结果写入保存的 `a0`。无符号范围检查与空表项检查共同拒绝负数编码、越界编号及表中空洞，返回 `-E_INVAL`。

保留新增的 `SYS_gettime=17` 和 `SYS_lab6_set_priority=255`。计时仍沿用课程的每 tick 约 10 ms 换算，乘法使用无符号计算后转为接口返回类型；不改变 A 的定时器或优先级语义。用户指针保持 RV64 宽度，`wait/exec` 的内存合法性由现有进程层检查。

### 用户侧

原骨架不论实参多少都读取五个变参，还使用 `lw` 载入地址参数。新封装明确接收五个 `uint64_t` 参数，未使用位置补零，将它们绑定到 `a1..a5`，调用号绑定到 `a0`，使用 `ecall` 和 `memory` clobber。这样既避免读取不存在的变参，也避免地址截为 32 位。

新增 `sys_exec(name,len,binary,size)`，其余原接口保持兼容；`sys_gettime`、`sys_lab6_set_priority` 及 `ulib.c` 的高层封装保留。

## 4. 本轮实际验证

环境：[原始工具版本](../logs/b-lab6-20261213/rr-special/environment.log)，GCC 10.2、QEMU 4.1.1、GNU Make 4.3。启动为 `virt`、默认 OpenSBI、默认 128 MiB，日志明确输出 `sched class: RR_scheduler`。

[干净构建日志](../logs/b-lab6-20261213/clean-build.log)记录 `make clean`、`make -j4 DEFS=-DLAB6_SCHED_RR` 成功。教师 `testbss` 源码故意越界，构建中的数组越界警告保留；未改写这个测试。

| 运行程序 | 本轮结果 | 原始日志 |
| --- | --- | --- |
| hello | 用户态打印、正常退出回收通过 | [日志](../logs/b-lab6-20261213/rr-suite/hello-qemu.log) |
| exit | 退出与等待通过 | [日志](../logs/b-lab6-20261213/rr-suite/exit-qemu.log) |
| yield | 主动让出通过 | [日志](../logs/b-lab6-20261213/rr-suite/yield-qemu.log) |
| forktest | fork 与回收通过 | [日志](../logs/b-lab6-20261213/rr-suite/forktest-qemu.log) |
| forktree | 多层进程创建回收通过 | [日志](../logs/b-lab6-20261213/rr-suite/forktree-qemu.log) |
| spin | 忙循环可被调度、kill/wait 通过 | [日志](../logs/b-lab6-20261213/rr-suite/spin-qemu.log) |
| waitkill | 可打断等待和终止通过 | [日志](../logs/b-lab6-20261213/rr-suite/waitkill-qemu.log) |
| pgdir | 页表打印调用通过 | [日志](../logs/b-lab6-20261213/rr-suite/pgdir-qemu.log) |
| testbss | BSS 清零检查和预期非法写终止通过 | [日志](../logs/b-lab6-20261213/rr-suite/testbss-qemu.log) |
| priority | 计时、设权重、fork/wait 正常；RR 下实测输出 `1 1 1 1 1` | [日志](../logs/b-lab6-20261213/rr-suite/priority-qemu.log) |
| b_interfaces | 教师 RR 自测、额外 RR 边界、用户 ABI、exec 和耗尽切换通过 | [最终日志](../logs/b-lab6-20261213/rr-special/b_interfaces-qemu.log) |
| c_lifecycle | 沿用的 COW、共享 mm、真实耗尽、跨页输出和回收通过 | [日志](../logs/b-lab6-20261213/rr-special/c_lifecycle-qemu.log) |

所有成功用例都要求出现 `init check memory pass.`，并拒绝内核或用户 panic。QEMU 在观察到收尾标记后由脚本终止，日志记录停止原因；不把它描述为内核自行关机。

### RR 与 ABI 专项的覆盖

- 从零初始化的模拟队列通过根目录教师 `test_lab6.c` 中的完整 RR 自测；只提取 RR 部分到临时副本，不创建假的 Stride，也不修改教师测试原件。
- 额外检查三进程 FIFO 次序、中间出队、回队尾、所有权与节点恢复、保留剩余时间片、负数及过大配额修正、连续 tick 到零、零值不下溢、空队列。
- 重复入队和 idle 入队设有断言保护；本轮未单独启动故意触发这些断言的负例镜像。
- 实际用户 `ecall` 验证编号 0、空洞 5、越界 256 和全 1 编码返回错误，以及 255 号设优先级接口。
- 向 `waitpid` 传入 `0x100000000`，要求返回 `-E_INVAL`，随后仍能正常回收退出码 42。这能区分保留高 32 位与错误截断成 NULL。
- 实际调用新 `sys_exec`，非法映像返回后旧程序继续；合法用户缓冲区 ELF 成功替换并执行 `exit(42)`，父进程取得退出码。
- 三个用户工作进程只计算和读时钟，不主动 yield 或阻塞。临时框架取证记录 `5→6→7→5` 的多轮耗尽切换，证明时钟触发的 RR 在真实用户态运行。该负载不是 Challenge 的四策略统一基准。

### COW 回归的范围

[b-lab6-cow.inc](../../tools/b-lab6-cow.inc)与[b-lab6-cow-user.c](../../tools/b-lab6-cow-user.c)注明来源于 Lab5 C 的已有测试，重新在 Lab6 RR 中运行，不冒充本轮新写的 COW 实现。内核部分在临时副本直接检查映射、引用与真实内存耗尽；用户部分真实进入 U 态验证写隔离、跨页退出码、重复等待和孤儿接管。

本轮空闲页恢复为 `31499→31499`，仅属于包含专项负载的该构建，不能沿用前序实验的绝对页数。用户态与内核侧断言的覆盖分别说明，没有把所有内核断言都称为用户调用。

## 5. 取证问题及修正

首次 [rr-suite 汇总](../logs/b-lab6-20261213/rr-suite/summary.log)通过了 10 个基础程序，但在 `b_interfaces` 后的宿主断言中失败：最初将耗尽取证放在 `schedule` 的回队之后，而 RR 入队会把零时间片补满，因此没有记录到 `slice=0`。当次[客体日志](../logs/b-lab6-20261213/rr-suite/b_interfaces-qemu.log)中用户和 RR 断言实际上已经通过，但整项不能据此提前判通过。

修正仅发生在测试脚本的临时注入代码：在回队及清调度标志前记录耗尽条件，实际切到另一进程时输出轨迹。随后只重跑受影响的接口/调度专项及尚未执行的 COW 专项，见[专项汇总](../logs/b-lab6-20261213/rr-special/summary.log)。RR 和系统调用正式实现未因该取证问题改变。首次记录保留，没有覆盖为成功结果。

两轮源文件哈希分别在 [基础轮 manifest](../logs/b-lab6-20261213/rr-suite/manifest.json)和[专项轮 manifest](../logs/b-lab6-20261213/rr-special/manifest.json)。它们记录的是基线加本轮未提交改动的源码，不应只拿 Git HEAD 当作测试源码的唯一标识。

## 6. 复现

在 Linux/WSL 中准备交叉编译器和 QEMU 的 PATH，从仓库根目录运行：

```bash
export PATH=/mnt/d/3nd_grade/OS/environment/riscv-toolchain/bin:/mnt/d/3nd_grade/OS/environment/qemu/bin:$PATH
make clean
make -j4 DEFS=-DLAB6_SCHED_RR
python3 tools/check-lab6-b.py --log-dir /tmp/lab6-b-review
```

脚本会创建独立临时副本，复制新增用户负载、注入断言和轨迹；不会改写正式 `proc.c`、`sched.c`。完整脚本可在一次运行中执行全部十二项。本轮实际分两次运行，命令和结果以已有日志为准。

普通构建默认 hello，也可直接 `make qemu`。选择指定用户程序时使用环境形式传 DEFS，以免覆盖 `build-%` 内层追加的 TEST 参数：

```bash
make clean
DEFS=-DLAB6_SCHED_RR make build-priority
make qemu
```

切换构建选项前清理对象。当前正式默认仍为 A 约定的 RR；最终默认 Stride 由 A/C 在对应策略完成后统一确认。

## 7. 时间片与拓展思考

RR 公平、实现直接，适合一般交互式轮转，但不会按权重分配不同 CPU 份额。较小时间片通常降低就绪任务等待首次运行的延迟，却增加调度、寄存器切换及可能的地址空间切换开销；较大时间片减少切换，但其他就绪任务等待更久，极端时接近 FCFS。本轮没有修改时间片上限做参数扫描，以上为机制分析而非额外性能测量。

要扩展带优先级的 RR，提示词应先明确“优先级”的语义：可采用多个优先级队列、同级 RR，或按权重分配配额；还应规定动态改优先级后的重排、抢占规则、默认值、防饥饿与测试。不能仅增加一个 priority 字段就声称已实现。

当前是单 hart 和全局队列，本地关中断不等于多核互斥。支持多核还需要明确每核/全局队列、锁与锁序、跨核唤醒、任务迁移、负载均衡、引用同步及并发测试。本轮没有实现或验证这些能力。

## 8. 下一阶段

B 后续已完成 FIFO、统一有限作业负载及 RR/FIFO 对照，并提供独立的 SJF 估计查询和测量契约。C 的真实 Stride/SJF 接入后，B 再执行完整教师评分，完成最终基础回归和四策略对照。不会以本轮 RR 自测替代最终评分。
