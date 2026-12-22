# Lab7 B → C 交接：条件变量

负责人：陈铭宇，2412559；日期：2026-12-22。

## 版本与完成范围

基线 `703553838e732e0121b893e53c0df2376bdb8780`，包含 A 的实现 `02e5d2d`。B 已完成 `monitor.c` 的 `cond_wait/cond_signal`、`monitor.h` 保护宏修正及接口注释；`lab7 function1` 已填 `2412559`。

**本轮没有 Git 提交或推送，尚无 B 提交 SHA。** 当前交付是本地工作树及证据中的 `source.patch`、输入哈希。C 在另一台机器不能仅拉取当前远端获得 B 实现；发布交接时应补入实际 B 提交号，C 再用 `git merge-base --is-ancestor <B_SHA> HEAD` 核对。不要把上述基线 SHA 当作 B 的实现提交。

## C 必须遵守的接口

- 用 `down(&mtp->mutex)` 进入管程。两个条件变量函数的调用者已经拥有管程。
- `cond_wait()` 返回时已继承管程，不再次获取 `mutex`。
- 空 `cond_signal()` 不留许可；有等待者时通知一个，通知者让出执行权并在 `next` 等待。
- 等待或退出时，若 `next_count > 0`，调用 `up(&mtp->next)`；否则 `up(&mtp->mutex)`。所有退出路径统一遵守。
- `phi_test_condvar(i)` 的调用者已在管程内，函数内部不再进入；条件满足时先置 `EATING` 再通知。
- 取叉时标记 `HUNGRY` 并检查，不满足就等待；还叉时置 `THINKING`，检查左右两位邻居。进餐/思考的睡眠放在管程外。
- 保持教师 `#include <assert.h>`、唯一 `check_sync()` 入口、原有信号量版及线程回收框架。C 在 `lab7 function2` 填学号 `2412456`。

## 已测与复现

独立源码副本中，RR 和 Stride 均通过：真实 B 对象编译、教师条件变量子集、普通进入者竞争、同一管程三轮复用、两个嵌套通知者、计数/队列恢复、线程回收、默认 hello 和最终内存恢复。详见 [证据和命令](../logs/lab7-b/README.md)、[个人报告](../parts/lab7-b-condvar.md)、[规格与提示词](../prompts/lab7-b-condvar.md)。

WSL Bash 中：

```bash
export PATH=/mnt/d/3nd_grade/OS/environment/riscv-toolchain/bin:/mnt/d/3nd_grade/OS/environment/qemu/bin:$PATH
cd /mnt/d/3nd_grade/OS/lab/lab7/github
python3 tools/lab7_b/verify.py --scheduler rr --evidence-dir /mnt/d/3nd_grade/OS/lab/lab7/lab7-b-rr-recheck
python3 tools/lab7_b/verify.py --scheduler stride --evidence-dir /mnt/d/3nd_grade/OS/lab/lab7/lab7-b-stride-recheck
```

归档目标必须尚不存在，换一台机器时调整路径。每次构建都在全新的临时树，不会修改正式 `check_sync.c`。子集原有 `50/50` 打印不是完整教师评分结果。

## 留给阶段 4

C 的三个函数仍未实现，本轮未运行完整 `make` 或 `make grade`，也未替 C 填空函数。C 完成后执行普通镜像、原版教师评分（目标 100/100），以及 `sleep`、`sleepkill`、`forktest` 等前序回归。评分使用固定 `/tmp/lab7_grade`，同机串行运行并保存日志。随后汇总根目录 Lab7 报告；旧 Lab6 报告和成绩不能作本轮结果。
