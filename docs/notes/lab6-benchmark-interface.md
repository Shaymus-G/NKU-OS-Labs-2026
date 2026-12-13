# Lab6 Challenge 1：统一基准与 C 的接入接口

2026-12-13，B 陈铭宇（2412559）。这是 B 提供的实现契约；C 的 Stride/SJF 和最终四策略验收仍需接入，不表示已经有四策略实测。

## 1. 使用入口

```bash
# 在 Linux/WSL 中准备课程交叉编译器、QEMU 的 PATH 后，从仓库根目录运行。
python3 tools/lab6-sched-bench.py --policies rr fifo --repeats 3 --log-dir /tmp/lab6-bench
```

脚本会复制 `Makefile/kern/libs/tools/user` 到临时目录，只在副本中安装基准钩子。正式 A 的 `proc.c/sched.c/trap.c`、教师评分和默认策略不改变。临时补丁会保存为 `*-instrumentation.patch`，位置变化会触发断言，不能静默漏注入。

`--smoke` 另外运行 FIFO 的 hello、exit、yield、forktest；`--scenarios equal long_first staggered` 选择负载，`--unit-iterations` 必须对各策略一致。默认每个估计工作单位对应 20000000 次固定递推，检查点间隔为 4096 次，全部作业初值相同。

## 2. SJF 估计值：在首次入队前可查询

新增 [lab6_sched_bench.h](../../kern/schedule/lab6_sched_bench.h) 提供：

```c
uint32_t lab6_bench_estimate(const struct proc_struct *proc);
```

C 的 SJF 文件可包含这个头文件，在选人或入队排序时查询估计工作量，选最小者；相同估计按实际入队先后。函数不会读取真实完成时间，也不会改变 Stride 的 priority。无基准宏时它是返回 1 的内联函数，因此一般进程使用固定默认估计，不需要额外链接基准或改 PCB。

基准模式中，进程在 `do_fork` 完成 PID/关系登记之后、调用 `wakeup_proc` 之前，会通过钩子注册到独立的作业表。登记时已有长度估计，进程暂时保持睡眠且没有入队。由后续定时器按到达计划唤醒，第一次 enqueue/pick_next 前即可查到该估计。

因此不需要 A 在 PCB 中新增字段；若 C 更改了接入方式，应一起复核首次选择前可用、默认值和单位，不能让子进程第一次运行后才报告长度。

## 3. 三种共同负载

每次 QEMU 启动只运行一种负载，包含三个有限计算作业。单位是声明的工作量，不是预测运行毫秒数，实际迭代数等于单位乘以 `unit_iterations`。

| 场景 | 作业 0/1/2 的工作量 | 相对于共同起点的到达 tick |
| --- | --- | --- |
| equal | 4、4、4 | 0、0、0 |
| long_first | 12、1、3 | 0、0、0 |
| staggered | 12、1、3 | 0、2、4 |

全部作业先创建为未入队状态；共同起点取创建完成后的第 2 个 tick，创建者先阻塞，框架有机会退回 idle。到达钩子在时钟中断内按序调用 `wakeup_proc`，同时记录实际首次就绪时间。前两种负载要求所有作业均已就绪后才有第一次执行。第三种验证真实就绪时间递增，并要求短作业在长作业完成前已经到达，不能只根据 PID 或创建顺序猜测到达。

这些是内核线程 CPU 工作负载。普通 S 态 trap 不直接抢占，所以所有策略共用一个检查点：只有 `current->need_resched` 为真才调用 `schedule`。RR/Stride 的 tick 会请求调度；非抢占 FIFO/SJF 的 tick 不应请求调度。没有为了测试而让 FIFO/SJF 定期 yield。

作业不主动阻塞或 yield；其完成后通过内核线程统一退出路径结束，由 init 调用 `do_wait` 回收。基准核对进程和空闲页恢复，随后保留 init 存活，宿主看到 `BENCH_DONE` 后停止 QEMU。

## 4. 加入 Stride / SJF

必须先实现真实策略，脚本不会生成替身：

| 策略 | 文件 | 类对象 | 启动标识 |
| --- | --- | --- | --- |
| RR | `default_sched.c` | `default_sched_class` | `RR_scheduler` |
| FIFO | `default_sched_fifo.c` | `fifo_sched_class` | `FIFO_scheduler` |
| Stride | `default_sched_stride.c` | `stride_sched_class` | `stride_scheduler` |
| SJF | `default_sched_sjf.c` | `sjf_sched_class` | `SJF_scheduler` |

选择不删除候选者，公共框架统一出队；出队需清除 rq，节点可复用。SJF 默认非抢占，相同估计的顺序必须稳定。基准中默认权重均为 1，作业长度是独立信息；不同权重的观察仍由教师 priority 程序完成。

```bash
python3 tools/lab6-sched-bench.py --policies rr fifo stride sjf \
  --repeats 3 --log-dir /tmp/lab6-four-policies
```

同次运行会检查相同工作量的最终 checksum 一致。还会检查 RR/FIFO 的队列顺序、SJF 对当前已就绪作业的最小估计选择、非抢占策略的单次选择及无 tick 调度请求、内存恢复、实际策略标识和 trace 计数。尚未实现的类会被明确拒绝，不会被视为已测。

## 5. 日志格式与指标定义

时间使用 RISC-V `rdtime` 的原始计数。当前 QEMU 4.1.1 virt 的 CLINT timebase 为 10000000 Hz，源码 `/hw/riscv/virt.c` 将 `/cpus/timebase-frequency` 设为 `SIFIVE_CLINT_TIMEBASE_FREQ`，其定义是 10000000。每行 `BENCH_CONFIG` 明确该频率；更换平台时必须同步核对频率，不可直接沿用毫秒换算。

- `BENCH_CONFIG`：协议版本、负载编号、作业数、单位迭代量、时钟频率和检查点间隔。
- `BENCH_JOB`：id、pid、估计、计划到达 tick、实际 ready/first/finish、累计排队时间、选择次数、调度请求次数、在该作业运行时观察到的 tick 数和结果 checksum。
- `BENCH_EVENT`：单调序号、时间和事件字段。kind=1 首次就绪，2 入队，3 派发，4 真正切到另一个进程，5 工作完成，6 首次进入工作函数。kind=4 还记录前一进程的状态、回队前剩余时间片及调度请求。
- `BENCH_RESULT`：实际切换数、直接作业到作业切换数、回收前后空闲页。

最终版 `first` 在工作函数实际入口记录，不是 `pick_next` 时刻；`finish` 在完成固定计算后、执行退出清理前记录。响应时间为 first-ready，周转时间为 finish-ready。累计等待按每次入队到派发的区间直接累加，不能用声明的工作量代替实际服务时间后反推。

`selections` 包含选回自己的情况；`resched_requests` 记录工作进程响应调度请求的次数，也可能选回自己，不能当成真正切换数。`switches` 只在 `next != current` 时增加，从第一个作业就绪到全部 wait 完成为止，计入 idle/init 和工作作业之间的切换；`task_switches` 仅补充统计直接工作作业之间的切换。所有策略采用相同边界。

事件缓存在客体内存，测量期间不逐条串口打印，完成后统一输出。时钟的原有周期打印仍保留，测量包含公共框架、计时及缓冲钩子的成本，并不是纯算法理论开销。

脚本输出：每次原始 QEMU 日志、各构建日志、环境版本、含未提交源码的 SHA-256 manifest、临时补丁、每作业 `jobs.csv`、每次运行 `runs.json`、三次均值与样本标准差 `summary.csv`。所有数据必须保留 run/scenario/policy，不能只摘一条最好看的结果。

## 6. 预期与适用范围

- 同时就绪时，FIFO 应按 0→1→2 完成；SJF 在 long_first 应按 1→2→0 完成。
- staggered 中长作业已开始后，非抢占 SJF 不应因短作业后来到达就打断它，不能把预期写成抢占式最短剩余时间。
- RR 应出现由时间片请求导致的重新选择；有限样本的时间与切换次数有主机负载和 tick 相位差异，需结合重复结果解释。
- 基准不是生产多核性能测试，也不替代用户态真实抢占和系统调用回归，更不替代教师评分。
