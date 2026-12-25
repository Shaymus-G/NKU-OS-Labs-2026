# Lab7 联合验收交接

尚文轩（2412456）交接给国峻赫（2412082）、陈铭宇（2412559）

## 交付版本

分支 `lab7`。接手版本 `af1111c2e827c6bc4d5619ee6a2ea386aa6b8ac8` 已包含国峻赫的 `02e5d2d` 和陈铭宇的 `8aabf4b`。**完整测试的源码版本为 `78b589587f6e91f07687f480ee7a4f2ffb120bbf`**，后续提交只涉及日志、报告和交接材料。[小组报告](../../report.md)对应 `f3b91718500d38e4c0ece47fd3e95ba757a1e6b6`。上次实验报告保留在 `410c673:report.md`。

| 提交 | 内容 |
| --- | --- |
| `087bdf5` | [管程版哲学家](../../kern/sync/check_sync.c)，三个函数及统一退出逻辑 |
| `7d529a2` | OpenSBI 控制台转接，按需启用 |
| `ef3ee88` | 等待环、重入和越权诊断，进入内核监视器 |
| `1b17a98` | 两代读者计数的简化 RCU 和回收测试 |
| `78b5895` | 隔离构建、真实等待者边界测试、写时复制和联合回归脚本 |
| `fe47c6f`、`5a914e2`、`f3b9171` | [验证结果](../logs/lab7-c/summary.log)、[个人分析](../parts/lab7-c-philosophers.md)、[扩展设计](../parts/lab7-challenges.md)、[提示词](../prompts/lab7-c.md)和总报告 |

## 接口与变更范围

- `phi_test_condvar` 在管程内先授权再通知。`cond_wait` 返回后不再争抢入口。退出优先交还 `next`。思考和进餐均在管程外，保持五人四轮。
- 进程控制块增加 `waiting_on`，沿用创建时的清零逻辑。监视器无输入时 `cons_getc` 将 SBI 的负返回值转换为 0，避免反复输出提示符。
- 默认 RR 和 hello，扩展用例仅在定义 `LAB7_CHALLENGE` 后执行。检查型互斥锁仅跟踪已接入的锁，RCU 在单 hart 上验证。现有信号量、等待队列、调度策略、教师 Makefile 和判分工具未因本轮接入而修改。

## 复测与演示

以下为尚文轩本机的 WSL 命令。其他机器激活各自的工具链。切换配置前退出 QEMU 并清理重建。

```bash
source ~/OSopt/env.sh
cd ~/NKU-OS-Labs-2026
unset DEFS
make clean && make -j4
make qemu
```

观察两种算法各完成 20 次进餐，随后出现 `hello pass.` 和 `init check memory pass.`。正常运行后按 Ctrl+A，松开再按 X。使用 UART 的环境直接执行 `make grade`。本机 OpenSBI 1.3 使用 semihosting，执行下面第一行。相同主机的教师评分须串行运行。

```bash
PATH="$PWD/tools/lab7_c/console:$PATH" make grade
python3 tools/lab7_c/verify.py --log-dir "$(mktemp -d)/lab7"
make clean && make -j4
```

[教师评分](../logs/lab7-c/grade.log)条件变量 50/50，管程版哲学家 50/50，合计 100/100。日志首行省略本机其余 PATH 项。[直接评分](../logs/lab7-c/native-grade.log)因串口文件为空得到 0 分，[同一注入镜像的输出](../logs/lab7-c/native-console.log)可核实两个 PASS。转接程序只把实际控制台输出写到评分器指定的文件。

14 项隔离回归中，10 项正常结束到达内存检查，4 项分别触发预期诊断后停在 `K>`。另行复跑的陈铭宇专项在 [RR](../logs/lab7-c/b-rr.log) 和 [Stride](../logs/lab7-c/b-stride.log) 下均通过。测试输入和镜像见[摘要清单](../logs/lab7-c/manifest.json)。

```bash
make clean && make -j4 DEFS=-DLAB7_CHALLENGE=1
make qemu DEFS=-DLAB7_CHALLENGE=1
```

模式 1 演示互斥交接与 RCU，检查 67 个对象均已回收。两行中的宏值同时改为 2 可演示双锁闭环，3 为重复申请，4 为临界区重叠，5 为越权释放。若本机 `make qemu` 抢占监视器输入，可在已构建模式 2 后用以下命令独立连接固件控制台，输入 `help`。此时 QEMU 自身的监视器已关闭，可从另一终端终止该次 QEMU 进程。[实际交互记录](../logs/lab7-c/monitor-help.log)

```bash
qemu-system-riscv64 -machine virt -nographic -bios default \
  -device loader,file=bin/ucore.img,addr=0x80200000 -serial null -monitor none
```

## 小组收尾

手册三个模块和两个 Challenge 在联合版本均有实现或答题记录。尚文轩确认后推送整个分支。国峻赫可在同一源码上核对定时睡眠、提前唤醒和内存回收，陈铭宇可复核管程交接及本机评分输出。三人核对报告署名和 AI 交互记录后按课程入口正式提交。
