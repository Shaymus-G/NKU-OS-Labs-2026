# Lab6 Challenge 1：FIFO 与统一调度基准

B：陈铭宇（2412559），2026-12-13。基于 A 的 `c3f16e0` 和本地已完成的 RR/系统调用实现。本阶段实现 FIFO、统一有限作业基准并完成 RR/FIFO 数据；Stride/SJF 及最终四策略对照待 C 接入。

## 1. 已交付内容

- [default_sched_fifo.c](../../kern/schedule/default_sched_fifo.c)：独立、非抢占 FIFO 类，启动名 `FIFO_scheduler`。
- [lab6_sched_bench.h](../../kern/schedule/lab6_sched_bench.h)：提供独立长度估计查询接口，无需改变 PCB。
- [lab6-sched-bench.inc](../../tools/lab6-sched-bench.inc)：三个有限内核作业、实际到达、计时和缓冲事件记录。
- [lab6-fifo-tests.inc](../../tools/lab6-fifo-tests.inc)：空队列、顺序、节点复用、计数及非抢占 tick 断言。
- [lab6-sched-bench.py](../../tools/lab6-sched-bench.py)：临时副本接入、实际 QEMU 跑测、行为验证和数据汇总。
- [给 A/C 的完整基准契约](../notes/lab6-benchmark-interface.md)：估计值、首次入队、测量边界和日志格式。

公共调度、进程和 trap 的正式文件不变。A 先前已经加入 FIFO/SJF 的声明与策略选择宏，本轮通过这些现有入口接入。测量钩子只由脚本写入临时副本，相关补丁保存在日志目录。

## 2. FIFO 的语义及实现

FIFO 按实际进入就绪队列的顺序选择，入队尾、选队首。`pick_next` 不出队，公共框架随后调用 `dequeue`。入队维护 `proc->rq` 与计数，出队使用 `list_del_init` 并清除 rq，防止重复入队和失效节点；idle 由框架排除。

FIFO 不使用时间片限制运行。其 `proc_tick` 不递减配额，也不因 tick 设置 `need_resched`，同时不能清除已有的显式让出请求。因此进程可以运行到主动 yield、阻塞或退出，再进入下一次选择。RR 的时钟处理不变，策略与机制仍分离。

自测验证了三个进程的入队顺序、中间节点摘除并重新回队、选择不删除、全部出队后的空队列，以及连续 100 次 tick 不改变配额、不制造重调度请求。已有调度请求不会被 FIFO tick 清掉。非法重复入队等路径设有断言，本轮没有故意触发 panic 的负例镜像。

## 3. 统一负载和首次就绪

| 场景 | 作业 0/1/2 的估计工作量 | 计划到达 tick | 含义 |
| --- | --- | --- | --- |
| equal | 4、4、4 | 0、0、0 | 等长，首轮选择前全部就绪 |
| long_first | 12、1、3 | 0、0、0 | 长、短、中按顺序就绪，首轮前全部可选 |
| staggered | 12、1、3 | 0、2、4 | 长作业先运行，短和中随后实际就绪 |

每个单位是 20000000 次固定的 64 位递推，每 4096 次计算检查一次 `need_resched`。所有算法使用相同代码、工作量、检查点和默认权重 1。checksum 验证同工作量的完成结果相同。

创建时将任务先登记为未入队，独立作业表已经保存估计值。以创建结束后第 2 个 tick 为共同释放起点，定时器按计划唤醒，并在真正入队时记录 ready。这样同时就绪情形不会被创建期间的抢先执行破坏，分批到达也不依赖“创建顺序等于到达”的猜测。

这是一组内核线程负载。当前 trap 不会任意抢占 S 态，RR/Stride 在共同检查点响应时钟产生的请求；FIFO/SJF 不会被强制周期性 yield。FIFO 实测长作业跨越数十个 tick、只被选择一次且没有调度请求，可与 RR 多次耗尽轮转对照。

## 4. 测量定义

每次 QEMU 只运行一组负载。事件先缓存在内存，完成后统一串口输出，避免每次切换都打印造成额外干扰。

- ready：首次实际加入就绪队列时刻。
- first：第一次进入工作函数的实际时刻。
- finish：固定计算完成、进入线程退出清理前的时刻。
- 响应时间：first-ready。
- 周转时间：finish-ready。
- 累计就绪等待：每段入队到派发的时间之和，直接记录，不用估计的计算量反推。
- switches：第一个作业就绪后到全部 wait 完成之间，`next != current` 的真实切换次数，包含 init/idle。
- task_switches：其中直接由工作作业切到另一工作作业的次数，作为补充口径。

`runs/selections` 和调度请求次数都可能包含选回自己的情况，不能代替 switches。所有策略统一边界。rdtime 频率按当前 QEMU virt 的 10000000 Hz 换算，源码核对及平台更换要求见接口文档。

## 5. 最终结果：RR/FIFO 各三种负载、每组三次

最终计量定义对应 [final-entry](../logs/b-lab6-bench-20261213/final-entry/validation.log)，共 **18 次实际 QEMU 运行通过**。表中响应和周转单位为 ms，数值为三次运行的“每组平均值”的均值 ± 样本标准差。

| 场景 | 策略 | 平均响应 ms | 平均周转 ms | 平均累计等待 ms | 实际切换次数 |
| --- | --- | --- | --- | --- | --- |
| equal | RR | 51.184 ± 0.054 | 341.597 ± 2.531 | 222.195 | 10、10、10 |
| equal | FIFO | 118.261 ± 1.992 | 236.163 ± 3.001 | 118.224 | 4、4、4 |
| long_first | RR | 43.630 ± 0.192 | 256.050 ± 2.025 | 99.680 | 10、10、10 |
| long_first | FIFO | 244.309 ± 2.924 | 400.253 ± 4.459 | 244.253 | 4、4、4 |
| staggered | RR | 23.478 ± 0.033 | 238.018 ± 0.645 | 80.073 | 10、10、10 |
| staggered | FIFO | 226.353 ± 2.521 | 383.415 ± 4.040 | 226.315 | 4、4、4 |

原始数据：[summary.csv](../logs/b-lab6-bench-20261213/final-entry/summary.csv)、[54 条每作业记录 jobs.csv](../logs/b-lab6-bench-20261213/final-entry/jobs.csv)、[18 次运行与顺序 runs.json](../logs/b-lab6-bench-20261213/final-entry/runs.json)、[环境](../logs/b-lab6-bench-20261213/final-entry/environment.log)、[含未提交源码的 manifest](../logs/b-lab6-bench-20261213/final-entry/manifest.json)。各 `*-run*.log` 保存完整客体输出和停止方式。

### 顺序与现象

三次重复中，FIFO 的首次运行和完成顺序都为 0→1→2。RR 在 equal 中首次及完成均为 0→1→2，但存在轮转；在 long_first 和 staggered 中，首次仍为 0→1→2，完成顺序变为 1→2→0。

例如 long_first 的短作业 1，三次平均响应在 RR 中约为 **50.932 ms**，FIFO 中约为 **351.877 ms**。FIFO 中长作业持续占用 CPU，短作业只能等待，出现长作业挡住短作业的现象。RR 让短作业在第一轮即可取得 CPU，并较早完成。

等长场景中，RR 改善首次响应；FIFO 让队首作业较早完成，本组平均周转更低、切换更少。不同指标需要分别解释，不能把响应改善写成所有指标都改善。这里的时间还包含公共框架、检查点、缓冲钩子和主机调度影响，不把时间差简单当成纯上下文切换成本，也不推广为生产系统的性能结论。

### 非抢占与回收的实际证据

[FIFO long_first 原始记录](../logs/b-lab6-bench-20261213/final-entry/fifo-long_first-run1.log)中，长作业观察到 34 个 tick，`selections=1`、`resched_requests=0`；其余两个作业随后运行。所有最终运行都通过同口径的 trace、完成工作量、到达顺序及空闲页恢复检查。FIFO 运行不会因为时间片到点就换下当前任务。

## 6. 普通用户程序回归与正式构建

除基准外，FIFO 模式实际运行四个正常用户程序，均完成用户退出回收：

- [hello](../logs/b-lab6-bench-20261213/final/fifo-smoke-hello.log)
- [exit](../logs/b-lab6-bench-20261213/final/fifo-smoke-exit.log)
- [yield](../logs/b-lab6-bench-20261213/final/fifo-smoke-yield.log)
- [forktest](../logs/b-lab6-bench-20261213/final/fifo-smoke-forktest.log)

这些运行使用正式 FIFO 实现，临时源码中的基准宏未启用，不执行长度注册、任务释放或测量钩子。刻意不把 spin 等依赖抢占才能终止的用例当作非抢占 FIFO 的正常验收负载。

正式仓库也执行了[干净 RR 构建及未注入的 hello](../logs/b-lab6-bench-20261213/root-clean-build.log)，[原始 QEMU 输出](../logs/b-lab6-bench-20261213/root-rr-hello.log)验证正常默认路径仍可启动。最终根目录构建产物保留普通 RR hello，而不是基准专用镜像。

## 7. 试跑发现的问题和校正

1. [pilot](../logs/b-lab6-bench-20261213/pilot/rr-equal-run1.log)最初每单位 2000000 次，等长任务约 11 ms，小于 RR 的 50 ms 时间片。客体完成，但基准的“RR 必须实际请求调度”断言拒绝了该样本。不能把未发生轮转的结果当成轮转对照。
2. 统一扩大到每单位 20000000 次，第二次 [pilot2](../logs/b-lab6-bench-20261213/pilot2/validation.log)的六组试跑通过，再执行三次重复。
3. 第一轮三次重复 [final](../logs/b-lab6-bench-20261213/final/validation.log)通过，但 first 当时采在派发钩子。复核后把它下沉到工作函数实际入口，新增首次执行事件，避免把切换前时刻直接叫首次运行。按最终定义重新执行完整十八次，本文数值只取 final-entry；不混合前后口径。

原始记录全部保留，试跑不是增加独立样本来美化统计。当前协议、测量位置和默认计算量已在脚本及接口文档中固定。

## 8. C 接续与尚未完成的内容

SJF 通过 `lab6_bench_estimate(proc)` 查询声明的长度，第一次入队前可用；相同估计按入队先后，未声明任务默认 1。无需 A 增加 PCB 字段。C 可按此接口接入，必要时与 A/B 一起确认变更。

在当前已存在的四策略选择入口上，C 定义真实 Stride/SJF 类后运行：

```bash
python3 tools/lab6-sched-bench.py --policies rr fifo stride sjf \
  --repeats 3 --log-dir /tmp/lab6-four-policies
```

目前 Stride/SJF 数据仍为待测，本文不填预测值。C 继续补两种策略的数据、适用范围和四策略总比较，A 复核公共接口；最终默认 Stride 与完整教师评分仍按分工完成。基准不修改教师评分，也不能替代它。

## 9. 局限与适用场景

FIFO 实现直接、切换少，适用于任务有限且响应要求不高的顺序批处理；遇到长短混合负载，短作业响应可能很差，无法保证交互响应。

RR 提供较均衡的执行机会，适合重视响应的负载，代价是更多选择与切换。当前实验没有扫描多个时间片大小，也没有量化单次切换成本。

SJF 在预测准确、当前候选可比较时可以改善部分平均指标，但真实系统通常不知道未来工作量；本基准仅使用声明值，其准确性是实验条件。非抢占版本不打断已经开始的长作业。Stride 的权重公平性还需 C 用 priority 和统一有限作业分别解释。

当前结果针对单 hart、固定合成 CPU 负载和当前 QEMU 环境，不涵盖 I/O 密集、多核迁移或通用内核抢占。缓冲测量减少串口干扰，但不是零成本观测。
