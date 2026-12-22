# B 独立验证证据

日期：2026-12-22。基线：`703553838e732e0121b893e53c0df2376bdb8780` 加本地 B 未提交修改。这里记录独立专项，未执行原版 `make grade`。

| 最终记录 | 对象编译 | 副本完整构建 | 内核专项、hello 与内存回收 | 验证脚本退出码 |
| --- | --- | --- | --- | --- |
| [RR](rr/summary.json) | 0 | 0 | PASS | 0 |
| [Stride](stride/summary.json) | 0 | 0 | PASS | 0 |

原始串口：[RR](rr/qemu.log)、[Stride](stride/qemu.log)。环境：[RR](rr/environment.txt)、[Stride](stride/environment.txt)。副本仅运行条件变量，不能把其完整构建等同于正式树集成构建。

## 实际命令

WSL Bash，仓库根目录：

```bash
export PATH=/mnt/d/3nd_grade/OS/environment/riscv-toolchain/bin:/mnt/d/3nd_grade/OS/environment/qemu/bin:$PATH
python3 tools/lab7_b/verify.py --scheduler rr --evidence-dir docs/logs/lab7-b/rr
python3 tools/lab7_b/verify.py --scheduler stride --evidence-dir docs/logs/lab7-b/stride
```

以上目标现已存在，复测时换一个新目录。脚本独立创建源码树，无需清理正式工作树。Stride 在子构建环境设置 `DEFS=-DLAB7_SCHED_STRIDE`；RR 清除继承的 `DEFS`。

每个目录包含基线、源码状态、`source.patch`、`summary.json`（全部输入文件和镜像摘要、命令及退出码）、对象/构建日志、环境、原始串口、`isolation.patch` 和保持原文的教师测试前缀 `teacher-subset.c`。

本目录的 Git 属性保留原始证据的换行字节；补丁及教师测试前缀包含骨架原有空白，不对这些取证文件应用源码空白检查。实际实现、验证脚本和文档仍执行常规检查。

## 判据和边界

教师条件变量前缀覆盖空通知、两等待者逐一唤醒、所有权和跨条件再次等待；额外入口覆盖普通进入者真正排队、通知者优先返回、管程复用三轮、嵌套通知者 `next_count == 2`、最终许可/队列/计数。所有测试在真实内核线程和教师信号量上运行。

六个必须出现的标记：

```text
[Test 1] Condition Variable: PASS (50/50)
[B extra] entrant priority/reuse/cleanup: PASS
[B extra] nested signalers/cleanup: PASS
[B isolated] condition-variable suite completed
hello pass.
init check memory pass.
```

额外要求没有 panic/FAIL。原始 `50/50` 字样来自未改写的子集，不表示执行了完整评分。QEMU 在全部标记后被脚本主动终止，最终两次归档的 QEMU 子进程与验证脚本均返回 0；这是宿主结束 idle 运行，不是内核自动关机。

构建日志保留了教师 `user/testbss.c` 故意越界访问产生的警告，该用户用例未运行。B 对象没有编译警告。

正式 `check_sync.c` 和 `tools/test_lab7.*`、`inject.py`、`grade.sh` 未改。隔离副本替换测试入口，只编入教师条件变量前缀，不编入 C 的哲学家用例。未测完整哲学家、独立用户 sleep/kill/fork 回归、SMP、长期公平性或 Challenge。
