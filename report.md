# Lab6 进程调度实验报告

| 姓名 | 学号 | 主要工作 |
| --- | --- | --- |
| 国峻赫 | 2412082 | 迁移内存、陷入和进程生命周期，初始化 PCB，接入时钟与调度框架 |
| 陈铭宇 | 2412559 | RR、系统调用与用户库、FIFO、有限作业基准和用户态专项测试 |
| 尚文轩 | 2412456 | Stride、SJF、HRRN、经典 CFS 的单核实现，联合回归、定量分析与报告汇总 |

本实验研究多个进程同时可运行时，内核如何选择下一个进程，以及调度规则如何影响 CPU 份额和作业响应。我们先恢复 Lab2 至 Lab5 的进程运行环境，把进程登记、就绪排队和上下文切换分开，再依次实现 RR、Stride 和扩展策略。最终内核默认使用 Stride。

实验基于 `lab6` 分支的 `360ab9c`，运行环境为 [GCC 10.2.0、QEMU 6.2.0](docs/logs/c-lab6/bench/environment.log)、[OpenSBI 1.3、单 hart、128 MiB](docs/logs/c-lab6/grade/default-qemu.log)。教师评分 **60/60**。独立实验中，固定权重的 Stride 在 15 万次派发后达到 1∶2∶3∶4∶5，六种策略在四种负载上共完成 72 次测量。

## 调度框架

### 从内核启动到首次调度

[内核入口](kern/init/init.c) 先初始化物理内存、异常入口和虚拟内存。接着 `sched_init()` 初始化定时器链表，选定 `sched_class`，令 `rq` 指向全局运行队列，设置最大时间片并调用策略的 `init`。随后 `proc_init()` 建立 PID 0 的 idle 和 PID 1 的 init。此时第一次唤醒 init 就需要向队列插入节点，因此调度器必须先于进程初始化。时钟和中断开启后，`cpu_idle()` 根据初始调度请求进入 `schedule()`，init 得到执行机会，再创建启动用户程序的线程。

[alloc_proc](kern/process/proc.c) 把 `rq` 置空，初始化 `run_link` 与斜堆节点 `lab6_run_pool`，把 `time_slice`、`lab6_stride` 设为 0，`lab6_priority` 设为 1。扩展字段随 PCB 清零。只有在内核栈、地址空间、寄存器现场和进程关系都准备好后，`do_fork()` 才通过 `wakeup_proc()` 发布新进程。

### Lab5 与 Lab6 的差异

本组 Lab5 的 `schedule()` 从 `proc_list` 上循环查找可运行者，没有独立的 `struct run_queue`。该链表还登记了睡眠、僵尸等进程。若仍沿用原查找方式，唤醒先后、优先级和策略维护的候选顺序都可能被绕过。

Lab6 保留进程登记链表，同时用 [run_queue](kern/schedule/sched.h) 管理正在排队等待 CPU 的就绪进程。`proc_num` 统计队内成员，`max_time_slice` 给出配额上限。RR 和 FIFO 需要常数时间的尾插与取首，使用 `run_list`。Stride 需要快速取最小累计值，使用斜堆根 `lab6_run_pool`。运行进程也可处于 `PROC_RUNNABLE`，但已从队列摘除。idle 始终在普通队列外。

[公共框架](kern/schedule/sched.c) 通过函数指针调用下表中的策略操作。容器结构和排序规则发生变化时，进程阻塞、恢复现场和地址空间切换仍沿用同一条路径。

| 调度类接口 | 调用时机 | 对状态的影响 |
| --- | --- | --- |
| `init` | 启动时绑定调度类后 | 建立空容器、计数、策略初值 |
| `enqueue` | 新进程就绪、阻塞解除或当前进程回队 | 设置所属队列，加入节点，计数加一 |
| `pick_next` | 每次重新选择 | 返回候选或 `NULL`，不出队。Stride 同时推进累计值 |
| `dequeue` | 候选被选中后、运行前 | 清理节点和队列归属，计数减一 |
| `proc_tick` | 普通进程收到时钟节拍 | 更新配额或服务量，按策略请求调度 |
| `account` | 唤醒、调度、改权重前 | 扩展的可选回调，只有 CFS 使用，用于结清最后一个 tick 之后的运行时间 |

### 从时钟中断到上下文切换

`IRQ_S_TIMER` 重设下一次时钟事件、递增 `ticks`，在 `current` 有效时调用 `sched_class_proc_tick(current)`。这里的 `need_resched` 把请求调度和实际切换分开。一次 tick 可以产生请求，但不能据此断定发生了进程切换。

```mermaid
flowchart TD
    T["时钟中断，重设时钟并增加 ticks"] --> V{"current 有效？"}
    V -->|否| R["返回原执行流"]
    V -->|是| I{"当前为 idle？"}
    I -->|是| D["标记请求，由 cpu_idle 检查"]
    I -->|否| P["调度类 proc_tick"]
    P --> U{"即将返回用户态？"}
    U -->|否| R
    U -->|是| E{"PF_EXITING 已置位？"}
    E -->|是| X["do_exit"]
    E -->|否| N{"need_resched 已置位？"}
    N -->|否| R
    N -->|是| S["schedule 关本地中断，结算并清请求"]
    D --> S
    X --> S
    W["阻塞或主动调度"] --> S
    S --> Q{"仍可运行且非 idle？"}
    Q -->|是| A["enqueue 回队"]
    Q -->|否| B["pick_next"]
    A --> B
    B --> F{"返回普通进程？"}
    F -->|是| G["dequeue"]
    F -->|否| H["选 idle"]
    G --> J["next.runs 加一"]
    H --> J
    J --> K{"next 与 current 不同？"}
    K -->|是| L["proc_run 切换页表与内核上下文"]
    K -->|否| M["恢复本地中断状态"]
    L --> M
```

用户态陷入后，[trap](kern/trap/trap.c) 在返回用户态前检查请求和退出标志。普通 S 态中断返回不会强制切换，内核中的等待和退出路径会主动调度。`wakeup_proc()` 在关本地中断的范围内把非就绪进程改成可运行、清等待原因，非当前进程才入队。重复唤醒可运行进程会告警。进程切换时，`proc_run()` 按需切换地址空间并通过 `switch_to()` 保存、恢复内核上下文。

## 时间片轮转与系统调用

[RR](kern/schedule/default_sched.c) 将 `run_link` 插到链表哨兵之前，即队尾。`pick_next` 查看哨兵的后继，空队列返回 `NULL`。出队使用 `list_del_init`，从而允许节点复用。入队检查 `rq == NULL` 和节点为空，防止重复挂接。剩余配额在 1 至 5 内就保留，耗尽、负数或超出上限则补到 5。tick 只在配额为正时递减，到零置请求。

[时钟驱动](kern/driver/clock.c) 在 10 MHz 时基上把下次事件安排在 100000 个计数后，名义节拍为 10 ms，完整 RR 轮次中的单个进程配额约 50 ms。[无主动让出测试](docs/logs/c-lab6/rr/b_interfaces-qemu.log) 捕捉到以下实际切换。

```text
B RR PREEMPT 5 -> 6 slice=0
B RR PREEMPT 6 -> 7 slice=0
B RR PREEMPT 7 -> 5 slice=0
```

RR 对持续就绪的等权任务给出规律的运行机会。时间片缩短可降低首轮等待，但提高切换、地址空间和缓存开销。时间片拉长则使排在后面的交互任务等待更久，长于作业剩余时间时效果接近 FIFO。

[用户库](user/libs/syscall.c) 与 [内核分发器](kern/syscall/syscall.c) 按 RV64 寄存器传参。`a0` 传调用号及返回值，`a1` 至 `a5` 传参数，空位补零，指针保留完整宽度。内核检查编号和空表项。`gettime_msec()` 读取 `ticks × 10`，`lab6_setpriority()` 改变当前进程权重，零按 1 处理。测试还覆盖非法调用号、执行新 ELF、跨页写回、父子写隔离和内存不足时的回滚。

**优先级 RR 的提示词扩展。** 要求每轮仍按队尾入队、队首派发，补充配额时按有界权重发放不同长度的时间片。明确定义权重上限、乘法溢出、变权生效时机和阻塞后余量。以持续争用下各权重的实际运行时间、低权重任务最大等待和零权重案例验收。这是设计题，本次 RR 实验保持等配额。

**多核条件。** 当前单一 `current`、全局队列和本地关中断只能保护单 hart 操作。多核版本的规格还需约束每核运行者和队列、跨核锁顺序、迁移时的唯一归属、远程唤醒与重调度中断、负载均衡，并验证并发唤醒和迁移时同一进程不在两核同时运行。

## Stride 与权重

[Stride](kern/schedule/default_sched_stride.c) 用斜堆保存累计值。每次选取最小者，同值以 PID 决定，单次增量为 `max(1, floor(2²⁰ / max(1, weight)))`。框架紧接着移除被推进的根，合并仍有序的左右子堆。空队列、队列归属和时间片的处理与 RR 遵守相同契约。

若初始累计值相同，令 D 为最大增量、m 为本轮最小值。若所有值在 [m, m+D] 内，只推进最小者至多 D，更新后极差仍不超过 D。按归纳法，此性质对持续竞争者一直成立。只要 D < 2³¹，两个 32 位无符号键的模差就能确定相对方向。实现取 D = 2²⁰，用上次推进前的最小值把游离于当前窗口的陈旧键拉回下界。细节见[回绕、晚到进程和堆删除分析](docs/parts/c-stride.md)。

令进程 i 的派发次数为 nᵢ、单次增量为 dᵢ。累计值差有界，长期 nᵢdᵢ 与 nⱼdⱼ 近似相同，因此 nᵢ/nⱼ 近似 wᵢ/wⱼ。要把派发次数换算成 CPU 时间，还要求各进程持续就绪且用满相近长度的配额。[五进程固定权重测试](docs/logs/c-lab6/classes/callbacks-hello-1.log) 在 150000 次真实回调选择中得到 10000、20000、30000、40000、50000 次派发。

### 用户态 priority 的结果

[教师程序](user/priority.c) 令五个子进程分别设置权重 1 至 5，在全局时间超过 2000 ms 后报告自旋次数 `acc`。下表按权重顺序列出第一轮原始计数。每个策略均独立启动三次。

| 策略 | 权重 1 | 权重 2 | 权重 3 | 权重 4 | 权重 5 | 首轮 sched result |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| [RR](docs/logs/c-lab6/classes/rr-priority-1.log) | 844000 | 840000 | 844000 | 840000 | 832000 | 1 1 1 1 1 |
| [Stride](docs/logs/c-lab6/classes/default-priority-1.log) | 412000 | 640000 | 856000 | 1064000 | 1316000 | 1 2 2 3 3 |
| [CFS](docs/logs/c-lab6/classes/cfs-priority-1.log) | 304000 | 576000 | 856000 | 1140000 | 1412000 | 1 2 3 4 5 |

[三轮数据](docs/logs/c-lab6/classes/priority.csv) 中，权重 5 的平均工作份额由 RR 的 19.88% 上升到 Stride 的 30.62%。Stride 第一次选中子进程时，子进程还没来得及修改初始权重，已经按权重 1 计了一步。两秒窗口只能容纳约 40 个完整配额，首轮影响依然明显。程序每 4000 次检查一次截止时间，最后按第一个计数归一化取整，进一步压缩了差异。`acc` 是相同循环的工作量代理，不能直接当成精确 CPU 时间。

## Challenge 1 · 有限作业比较

在 RR、Stride 之外实现了非抢占 [FIFO](kern/schedule/default_sched_fifo.c)、[SJF 和 HRRN](kern/schedule/default_sched_sjf.c)。FIFO 先到先服务，SJF 从当前就绪者中取最短估计，HRRN 最大化 `1 + 等待时间 / 预计服务时间`，同值均按入队顺序。估计在第一次唤醒前登记，普通进程默认 1。三者均保留主动让出、阻塞和退出引起的调度。

[统一基准](tools/lab6-sched-bench.py) 比较等长同批、长作业先入队、分批到达和最短作业排末四种情形。每次运行三个作业，每单位工作量为 20000000 次固定递推。六种策略分别重复三次，记录实际就绪、首次进入工作函数、完成及切换事件。在 S 态每 4096 次迭代检查一次已有调度请求。各作业完成后核对校验和与空闲页恢复。

下表取工作量为 12、1、3 的同批场景。响应时间为首次执行减就绪，周转时间为完成减就绪。两列响应分别针对单个作业，周转取三个作业的平均值。时间单位均为 ms，切换次数包含 idle 和 init，仅在实际更换进程时增加。

| 策略 | 短作业响应 | 长作业响应 | 平均周转 | 平均切换次数 |
| --- | ---: | ---: | ---: | ---: |
| RR | 51.07 | 0.14 | 324.2 | 12.0 |
| Stride | 51.19 | 0.26 | 324.9 | 11.0 |
| FIFO | 434.47 | 0.16 | 494.9 | 4.0 |
| SJF | 0.12 | 146.70 | 255.2 | 6.0 |
| HRRN | 446.06 | 0.20 | 506.7 | 4.0 |
| CFS | 10.75 | 0.16 | 312.7 | 31.0 |

SJF 把短作业提前，代价是长作业的首次响应延至 146.70 ms。若短作业晚两个 tick 到达，SJF 无法打断已运行的长作业，其短作业平均响应变为 417.47 ms。最短作业排末时，FIFO、SJF、HRRN 的首次执行顺序分别为 0→1→2、2→1→0、0→2→1。HRRN 首次选择时等待时间都为零，第一项结束后才体现等待与长度的比值。

因而，FIFO 适合重视简单顺序的有限批处理。SJF 在估计可靠时降低平均周转，但持续到来的短作业可能推迟长作业。HRRN 引入等待项来缓解这种偏向。RR 适合轮流响应，Stride 适合持续的加权分配。完整的[四场景统计与局限](docs/parts/challenge1-scheduler-comparison.md)列出 24 组均值、样本标准差、等待时间和直接作业切换次数，原始材料见[作业表](docs/logs/c-lab6/bench/jobs.csv)和[运行轨迹索引](docs/logs/c-lab6/bench/runs.json)。

## Challenge 2 · 经典 CFS 的单核实现

如果一个线程每次获选后很快主动让出，另一个用完整个时间片，单纯统计派发次数就会高估前者得到的服务。[本组 CFS](kern/schedule/default_sched_cfs.c) 参考 [Linux 经典 CFS 设计文档](https://docs.kernel.org/scheduler/sched-design-CFS.html)，用 `rdtime` 的实际增量按 `1024 / weight` 加权，增加进程的 `vruntime`。时钟到来、调度、唤醒其他任务以及改权重前结算，避免漏掉不足一个 tick 的执行时间。带权的服务量越少，进程越靠近队首。

运行队列维护不下降的 `min_vruntime`。新进程和睡眠返回者的过旧值会被抬到这个下界。同值按先后顺序入队。tick 到来时，如果队首的虚拟运行时间不大于当前进程，就请求重新调度。小规模实验采用有序链表，入队 O(n)、取首 O(1)，省去了完整红黑树和多核负载均衡机制。

三轮 `priority` 中权重 5 平均获得 33.11% 的工作量。等长负载下，CFS 平均首次响应 10.4 ms，切换 47 次。RR 分别为 51.3 ms 和 10 次。更快响应伴随更频繁的切换，实验没有单独测出每次切换的耗时。详见[记账方法与测试边界](docs/parts/challenge2-cfs.md)。

## 验证与复现

### 教师评分及独立验证

[评分日志](docs/logs/c-lab6/grade/final.log) 记录了退出码 0。原版脚本显示如下。

```text
lab6 injection complete
priority:                (3.7s)
  -check result:                               -RR Scheduler:                             OK
  -Stride Scheduler:                         OK
OK
  -check output:                             OK
Total Score: 60/60
```

教师脚本检查 RR 和 Stride 回调各 10 分，用户程序关键输出 30 分，基础自检 10 分。权重比例和扩展策略另做验证。

| 验证 | 实际结果 | 证据 |
| --- | --- | --- |
| 默认启动与策略选择 | 默认 Stride 运行 hello 和 priority，冲突宏在编译期被拒绝 | [启动](docs/logs/c-lab6/grade/default-qemu.log)、[权重](docs/logs/c-lab6/grade/priority-qemu.log)、[互斥](docs/logs/c-lab6/grade/conflict.log) |
| RR 回归 | 10 个基础用例、ABI 与抢占专项、COW 专项均通过 | [12 项](docs/logs/c-lab6/rr/summary.log) |
| Stride 回归 | 10 个基础用例和 COW 专项均通过，专项空闲页 31512 → 31512 | [11 项](docs/logs/c-lab6/stride/summary.log)、[COW](docs/logs/c-lab6/stride/c_lifecycle-qemu.log) |
| 回调和用户程序 | 28 次启动，含三种策略的权重重复实验 | [结果](docs/logs/c-lab6/classes/validation.log) |
| 有限作业 | 72 次基准、216 条作业记录，另有 FIFO 的 4 次普通启动 | [结果](docs/logs/c-lab6/bench/validation.log)、[统计](docs/logs/c-lab6/bench/summary.csv) |

### 构建与切换

在仓库根目录执行，切换策略前清理旧对象。以下命令适用于尚文轩的 WSL 环境，其他环境使用各自的交叉工具链路径。

```bash
source ~/OSopt/env.sh
cd ~/NKU-OS-Labs-2026
make clean
make -j4 build-priority
make qemu
```

看到 `init check memory pass.` 后，按 Ctrl+A，松开后按 X 退出。内核中 init 仍存活，日志中的宿主停止是测试结束方式。要比较 RR，执行 `make clean && DEFS=-DLAB6_SCHED_RR make -j4 build-priority && make qemu`。显式策略宏统一以 `LAB6_SCHED_` 开头，可选后缀为 `RR`、`STRIDE`、`FIFO`、`SJF`、`HRRN` 和 `CFS`。加入新策略时定义类对象和回调，在 [default_sched.h](kern/schedule/default_sched.h) 声明，在 `sched_init` 的互斥检查与绑定分支中登记即可。

```bash
make grade GDB=./tools/lab6-grade-gdb
python3 tools/check-lab6-b.py --log-dir /tmp/lab6-rr
python3 tools/check-lab6-b.py --policy stride --log-dir /tmp/lab6-stride
python3 tools/check-lab6-c.py --log-dir /tmp/lab6-classes
python3 tools/lab6-sched-bench.py --policies rr fifo stride sjf hrrn cfs \
  --smoke --repeats 3 --log-dir /tmp/lab6-bench
```

本机 OpenSBI 使用 semihosting，裸 `make grade` 的[首次日志](docs/logs/c-lab6/grade/native-initial.log)显示 `no $qemu_out`。[转接脚本](tools/lab6-grade-gdb) 将 GDB 实际收到的输出追加到评分器读取的文件。课程的评分条件、测试程序和 QEMU 包装器未改。若本机输出已直接进入串口文件，可直接运行 `make grade`。评分会清理构建产物。

## 需求设计与问题修正

| 模块 | 提示词与规格设计 | 发现与修正 |
| --- | --- | --- |
| [公共框架](docs/parts/a-scheduler-framework.md) | [国峻赫的记录](docs/prompts/a-lab6-ai-assistance.md) 将 PCB、tick 和队列归属分别写为可检查的前后条件 | 旧的第 100 tick 早停会截断约两秒的用户程序。评分模式改在回收检查后进入监视器 |
| [RR 和系统调用](docs/parts/b-round-robin.md) | [陈铭宇的规格](docs/prompts/b-lab6-rr-syscall.md) 约束余量、节点复用、RV64 参数宽度及分发边界 | 在清除请求之前采集过期原因，在真正换人时记录切换，避免进程回队时补满配额而漏记时间片耗尽 |
| [FIFO 和基准](docs/parts/b-fifo-benchmark.md) | [基准提示词](docs/prompts/b-lab6-fifo-bench.md) 固定计算量和事件定义 | 初次负载不足一片，扩大迭代量。首次执行采样从派发点移到工作函数入口 |
| [Stride 和扩展](docs/parts/c-stride.md) | [尚文轩的规格和完整提示词](docs/prompts/c-lab6.md) 规定回绕差值、归属、权重边界、非抢占和时间记账 | 发现长时间睡眠后键可能离开可比较区间，增加窗口校正和迟到测试。分离短窗口工作量与长期派发比例 |

## 与操作系统原理的联系

可运行状态描述运行资格，就绪队列进一步区分排队者和执行者。调度类负责选择，分派路径负责切换现场，这对应机制与策略的分离。时间片限定连续服务机会，权重规定长期份额，响应、等待和周转则衡量不同的用户体验。实验中的 CPU 负载、声明长度、单 hart 和统一检查点使这些目标易于对照，也限定了结果的适用范围。

本实验未涉及多核亲和性与跨核运行队列迁移、实时任务的截止期和可调度性分析、互斥资源导致的优先级反转与继承，以及 I/O 密集任务的动态服务时间预测。仅凭这些有限作业的均值无法推断上述条件下的行为。
