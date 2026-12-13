# Lab6 联合验收交接

尚文轩（2412456） · 2026 年 12 月 14 日 · `lab6`

国峻赫、陈铭宇，联合版本已经在你们的 `d8fa46f` 基础上完成。默认策略已切到 Stride，显式 RR、FIFO 仍可用，另接入 SJF、HRRN 和经典 CFS 的单核实现。包含所有算法的被测提交为 `360ab9c`，本机教师评分 60/60，六种策略的 72 次统一实验通过。[总报告](../../report.md) 已汇总三人的工作。功能和报告已经在同一分支收齐，后续无需再轮流改默认入口或补跑数据。

## 提交索引

| 提交 | 内容 |
| --- | --- |
| `26d093b` | 默认 Stride、斜堆与回绕、用户程序和局部队列测试 |
| `c9f0cac` | OpenSBI 控制台输出转接及首次空日志记录 |
| `e2ae606` | SJF、HRRN、第四种负载与按事件验证选择规则 |
| `da426cc` | CFS、实际运行时间结算、唤醒下界与权重测试 |
| `360ab9c` | Stride 迟到进程窗口、RR 与 Stride 共用回归入口，联合测试源码 |
| `7f0a7e5` | 评分、基础回归、权重计数及六种策略的逐次证据 |
| `80a5f0a` | 个人章节、完整规格与提示词、两项 Challenge 的结果 |
| `a1c5fc1` | 总报告与复现说明 |

## 验收结果

- [教师评分](../logs/c-lab6/grade/final.log) 60/60，退出码 0。教师 `tools/grade.sh`、`tools/inject.py`、`tools/test_lab6.c`、`user/priority.c` 和 Makefile 保持原样。教师脚本不考核精确权重比例或两个 Challenge。
- [RR 12 项](../logs/c-lab6/rr/summary.log)、[Stride 11 项](../logs/c-lab6/stride/summary.log) 全通过。含 COW 分裂和回收、父子写隔离、等待与退出。RR 另有系统调用与无主动 yield 的抢占专项。
- [调度回调和用户态验证](../logs/c-lab6/classes/validation.log) 共 28 次。五个权重固定时 [150000 次派发](../logs/c-lab6/classes/callbacks-hello-1.log) 恰为 10000、20000、30000、40000、50000。教师程序三轮 RR、Stride、CFS 分别显示 `1 1 1 1 1`、`1 2 2 3 3`、`1 2 3 4 5`。Stride 的初次计费发生在子进程设置权重之前，短窗口与长期实验要分开讲。见[工作量计数](../logs/c-lab6/classes/priority.csv)。
- [统一实验](../logs/c-lab6/bench/validation.log) 采用六种策略 × 四种到达或长度组合 × 三次重复，另做 FIFO 四项普通用户回归。[216 条记录](../logs/c-lab6/bench/jobs.csv) 和 [24 组统计](../logs/c-lab6/bench/summary.csv) 已核对。同批长短作业中，短作业的平均响应从 FIFO 的 434.47 ms 降至 SJF 的 0.12 ms。分批到达时，SJF 不能抢占正在执行的长作业，短作业响应升至 417.47 ms。
- 证据根目录为 [docs/logs/c-lab6](../logs/c-lab6/)。为便于 Git 展示，文本采用 LF，固件横幅中的 NUL 字节显示为 `\x00`，补丁空上下文行省略单个空格。所有实验数据均保留。六份测量补丁内容相同，可用 `git apply --check` 核对，无需应用到正式代码。

## 复现与现场演示

在 WSL 仓库根目录执行，按各自环境激活工具链。尚文轩使用 `source ~/OSopt/env.sh`，环境为 QEMU 6.2、OpenSBI 1.3、GCC 10.2、单 hart、默认 128 MiB。

```bash
git branch --show-current
git merge-base --is-ancestor 360ab9c HEAD
make clean
make -j4 build-priority
make qemu
```

观察 `sched class: stride_scheduler`、五个 `acc`、`sched result` 和 `init check memory pass.`。按 Ctrl+A，松开后按 X 退出。对比另一策略前清理对象，例如 `make clean && DEFS=-DLAB6_SCHED_RR make -j4 build-priority && make qemu`。对比 CFS 用 `LAB6_SCHED_CFS`。FIFO、SJF、HRRN 适合用有限作业基准演示。

```bash
# 课程环境可直接收串口输出时
make grade

# 尚文轩的 OpenSBI 1.3 环境选这一条
make grade GDB=./tools/lab6-grade-gdb
```

两条按环境选一条。评分使用固定目录和调试端口，串行运行。普通命令在本机遇到 `no $qemu_out`，原因和转接方法见[记录](../prompts/c-lab6.md)。评分后可 `make clean && make -j4` 恢复默认 hello 镜像。

```bash
python3 tools/check-lab6-b.py --log-dir /tmp/lab6-rr
python3 tools/check-lab6-b.py --policy stride --log-dir /tmp/lab6-stride
python3 tools/check-lab6-c.py --log-dir /tmp/lab6-classes
python3 tools/lab6-sched-bench.py --policies rr fifo stride sjf hrrn cfs \
  --smoke --repeats 3 --log-dir /tmp/lab6-bench
```

## 公共接口与答辩分工

- **国峻赫**可重点讲 `sched_init → proc_init`、唤醒、tick、idle 回退、`schedule → proc_run`，以及为何需要区分 `proc_list` 和运行队列。默认宏已在 `sched.c` 统一处理，多个策略宏会[编译报错](../logs/c-lab6/grade/conflict.log)。
- **陈铭宇**可重点讲 RR 时间片、RV64 传参和 [FIFO 先期基准](../parts/b-fifo-benchmark.md)。正式数据按同一 QEMU 环境重跑，新增的事件 tick 用于重算 HRRN 选择。原有三种场景保留，新增 `short_last`。
- **尚文轩**讲 [Stride](../parts/c-stride.md)、[Challenge 1](../parts/challenge1-scheduler-comparison.md) 与 [Challenge 2](../parts/challenge2-cfs.md)。扩展在 PCB 末段加入等待起点与 CFS 记账字段，运行队列增加下界，调度类增加可选 `account`。改权前结算旧服务量，原 ABI 不变。

本轮实测限于尚文轩的单 hart 环境。没有以本次结果代替另外两台机器的独立运行。共享分支发布后，请按同一版本通读报告，核对姓名、学号和各自的提示词记录，按课程入口提交。
