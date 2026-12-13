# Lab6 B 阶段交接：任务 1～4

陈铭宇（2412559），2026-12-13。实现基线为 `c3f16e0`，本阶段交付任务 1～4；各实现和文档提交以 Git 历史为准。

## 已完成

- `kern/schedule/default_sched.c`：完整 RR 五回调，`default_sched_class.name = "RR_scheduler"`。
- `kern/syscall/syscall.c`：恢复前序系统调用与分发，保留 Lab6 gettime 和 set_priority。
- `user/libs/syscall.c`、`syscall.h`：显式 RV64 参数封装，保留原接口并增加 `sys_exec`。
- 干净构建通过，10 个基础用户程序和 2 个专项通过；[详细报告](../parts/b-round-robin.md)、[基础结果](../logs/b-lab6-20261213/rr-suite/summary.log)、[最终专项](../logs/b-lab6-20261213/rr-special/summary.log)。
- 新增 `default_sched_fifo.c`，非抢占 FIFO；四个普通用户程序回归通过。
- 统一基准提供三类有限作业、时钟触发实际到达、缓冲轨迹和响应/周转/等待/实际切换指标；RR/FIFO 各三场景、每组重复三次，最终十八次全部通过。
- [Challenge 报告及实测表](../parts/challenge1-scheduler-comparison.md)、[C 的接入契约](lab6-benchmark-interface.md)、[最终基准数据](../logs/b-lab6-bench-20261213/final-entry/summary.csv)。

## 队列契约

`rq != NULL` 表示仍在就绪队列中，选中出队后置 NULL；出队用 `list_del_init`，允许再次入队。运行中的普通进程不留在队列里。`pick_next` 只选不删，公共框架随后出队；idle 由框架排除。有效剩余时间片保留，耗尽、负数或过大值入队时补满。tick 到零只请求调度。

A 的 `proc.c/proc.h`、trap、内存和公共调度正式实现未改动；教师评分文件也未改。临时测试副本会加入 RR/COW 断言和切换轨迹，正式镜像不包含这些取证改动。

## 复现与证据

在 Linux/WSL 配好 RISC-V 工具链和 QEMU PATH 后：

```bash
make clean
make -j4 DEFS=-DLAB6_SCHED_RR
python3 tools/check-lab6-b.py --log-dir /tmp/lab6-b-review
python3 tools/lab6-sched-bench.py --policies rr fifo --repeats 3 \
  --smoke --log-dir /tmp/lab6-bench-review
```

日志记录真实用户 ELF exec 后退出 42、非法编号与 RV64 高位指针、CPU-bound 无 yield 的耗尽切换，以及 COW 耗尽/隔离/引用恢复。首次测试脚本的耗尽取证位置不当导致宿主断言失败，已修正并保留失败轮记录，具体过程见报告。QEMU 在回收标记出现后由脚本停止。

## 仍待完成

1. C 按接入契约实现真实 Stride/SJF 后，补齐同负载数据和四策略比较；当前只有 RR/FIFO 实测，不填预测结果。
2. SJF 可包含 `lab6_sched_bench.h` 并查询 `lab6_bench_estimate(proc)`；元数据在首次入队前已有值，非基准默认 1，无需 A 增加 PCB 字段。C 如更改接入方式，与 A/B 一起复核，不要复用 Stride priority 充当作业长度。
3. C 接入真实 Stride/SJF 后联合复测；由 A 统一最终默认策略，保留显式 RR 选择。
4. B 最终运行教师 `make grade`。本轮没有运行完整评分，没有声称 60/60，也没有为评分创建 Stride 替身。
5. 当前分支根报告仍为 Lab5 资料，C 后续汇总 Lab6；不要把历史 130/130 当作当前实验结果。
