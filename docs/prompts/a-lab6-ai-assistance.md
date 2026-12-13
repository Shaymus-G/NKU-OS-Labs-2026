# Lab6 A 部分：AI 辅助问答与实现复现

**负责人：** A（国峻赫，2412082）　**对应分支：** `lab6`  
**阶段基线：** Lab6 骨架 `74495f1` → A 实现 `5771f47`；前序实现参考 Lab5 `f6241c4`。  

## 第 1 轮：先读手册，决定 A 到底要做什么

### 学生提问

> 我选了 A 分工任务，目前仓库已经导入老师给的 Lab6 骨架。附件是手册和源码压缩包，前一阶段 Lab5 已经完成。手册一边说要补实验 2/3/4/5，一边又讲 RR 和 Stride，我有点分不清自己这一轮要交什么。请先用一个进程真的被 CPU 选中的例子解释本实验，再按 A、B、C 分工给我列出我应该读的文件和交付顺序。我们组要做 Challenge 1，三人按顺序直接改共享 `lab6`，不要建个人分支。

### AI 回答

Lab6 把 Lab5 已经能运行的用户进程接到一套可换算法的调度器上。例如，A 进程正在循环计算，B 进程已准备好但还没轮到。定时器送来一个节拍，当前算法可以扣掉 A 的剩余时间片。用 RR（时间片轮转）时，如果 A 的配额用完，算法让 A 带上“需要重新调度”的标记。内核在返回用户态前据此进入 `schedule()`，让仍可运行的 A 回队、选中 B、把 B 从队列摘出来并切换。换成非抢占 FIFO 后，时钟仍会到来，只是它不因时间片到点要求 A 让出。这里共用的是**如何安全切换**，变化的是**为何要换、下一次选谁**。

| 阅读顺序 | 看哪里 | A 的交付 |
| --- | --- | --- |
| 1. 找迁移缺口 | `kern/mm/`、`kern/trap/`、`kern/process/`，对照 Lab5 正常版本和 Lab6 的 `lab2`–`lab5` 注释 | 接回内存、地址空间、进程生命周期、陷入入口和返回；保留 Lab6 的新增接口 |
| 2. 跟启动顺序 | `kern/init/init.c`、`kern/process/proc.c`、`kern/process/proc.h` | 保证先初始化调度类和队列，随后创建进程；为新进程初始化六个调度字段 |
| 3. 理清框架 | `kern/schedule/sched.h`、`sched.c`、`kern/trap/trap.c` | 实现公共 `schedule()`，把时钟节拍交给选定的调度类，说明唤醒、回队和切换条件 |
| 4. 预留扩展 | `kern/schedule/default_sched.h`、`sched.c` | 给 RR、Stride、FIFO、SJF 一个统一选择入口；与 B/C 对齐队列约定 |
| 5. 阶段验证 | 根目录 `Makefile`、`tools/` | 编译相关目标、检查差异、提交推送并交接；联合版本再跑 QEMU、评分和策略对照 |

B 接回系统调用和用户库入口，保留 Lab6 新增的 `gettime`、`lab6_set_priority`，负责 RR、FIFO 和共用实验负载。C 负责 Stride、SJF 和策略对照。A 的 Challenge 1 是**公共接入与联合复核**。若 C 需要在 PCB 中加 SJF 长度估计，双方确认字段和何时赋值后再接入，不能把 Stride 权重硬当作作业长度。

下一步先确认当前确实是教师骨架，再按文件看缺口。照小组顺序在共享分支上操作；不要为了解决一处空缺把整个 Lab5 源码覆盖上去。

## 第 2 轮：确认分支、找缺口，写一条可以交给 AI 的完整需求

### 学生提问

> 我在 WSL 仓库里，`git log -1 --oneline` 是 `74495f1`，和 `origin/lab6` 一致；`git status` 还有一些 `?? docs/logs/a-*.log` 和一个旧 Lab5 补丁。能直接开始吗？请告诉我如何用只读命令比较两阶段、哪些输出才值得提供给 AI，并给一份明确到文件、接口、边界和检查条件的 spec。我希望能生成能检查的补丁，不能把 B/C 的任务或评分脚本一并改掉。

### AI 回答

可以。那几项 `??` 是 Git 未跟踪的本地文件，若没有重名或被构建引用，本次 A 开发无需移动或删除它们。提交时明确点名要暂存的路径即可。先运行：

```bash
cd ~/NKU-OS-Labs-2026
git switch lab6
git pull --ff-only origin lab6
git status -sb
git log -1 --oneline
make print-proj
git cat-file -e f6241c4:kern/schedule/sched.c
git grep -n -E 'lab[2-6].*(YOUR CODE|补充)' -- kern
git show f6241c4:kern/schedule/sched.c
git --no-pager diff f6241c4 74495f1 -- \
  kern/init/init.c kern/process/proc.h kern/schedule/sched.h kern/schedule/sched.c
```

`make print-proj` 预期为 `lab6`；`git cat-file -e` 成功通常没有输出，表示旧提交里确实有可参考的文件。若已有人提交后续代码，先用 `git log -5 --oneline` 核对当前状态，不回退共享分支去重来。比较时重点提供：两版的启动顺序、Lab6 的 `proc_struct` 和 `sched_class`、Lab6 现有 `sched_init/wakeup_proc`、旧版 `schedule/sched_tick`，以及确切的填空标记。若 AI 把别的 uCore 版本中的队列或函数当成了本项目已有实现，这些片段可以直接纠正它。

**可完整复制的实现提示词（含 spec）：**

> 请基于教师 Lab6 骨架 `74495f1` 和小组 Lab5 参考版本 `f6241c4`，生成 A 分工的变更。先列出需要恢复的函数、必须保留的 Lab6 接口以及预计修改的文件，再给出可检查的源码或补丁。
>
> 1. 只按缺口接回物理页分配、页表/虚拟地址空间、进程创建/退出/等待、装载和 trap。保留教师的内存自检、Lab6 的启动调用顺序、`lab6_set_priority()` 和调度字段。沿用 Lab5 的 COW 时同时带回父子映射保护、引用计数、写缺页重试和内核向用户缓冲区写回的处理；失败时释放未完成的资源。
> 2. 在 `alloc_proc()` 的 Lab6 标记处初始化 `rq`、`run_link`、`time_slice`、`lab6_run_pool`、`lab6_stride`、`lab6_priority`。保留原有 PCB 字段，创建对象时不入队。
> 3. 在 `interrupt_handler()` 的时钟分支重设定时器、递增 tick，在 `current` 有效时调用 `sched_class_proc_tick(current)`。保留原有的非时钟处理，禁止在这里硬编码 RR 或每 tick 无条件要求普通进程切换。
> 4. 在 `sched.c` 完成 `schedule()`，沿用已有的 `sched_init()` 与 `wakeup_proc()`。关本地中断保护队列，清掉旧进程的重调度标记，只将仍可运行的普通进程放回。先 `pick_next()` 后 `dequeue()`；空队列选 idle；同一进程不做上下文切换。为 FIFO、SJF 增加类声明和构建选项，阶段默认仍是 RR，拒绝多个策略宏同时定义。
> 5. 不填 B/C 的算法空白、不改系统调用或用户库文件、不修改教师评分的断言和期望输出。保留手册中的 Lab6 标记，我核对之后再填个人学号。给出对象编译命令、结果判据、后续联调依赖和具体检查方法。组员在共享 `lab6` 串行交接，不建个人分支。

验收条件也应写进需求：新 PCB 能安全交给未来的策略；睡眠/僵尸进程不会重新入队；没有候选时 idle 回退；选回自己不切换；扩展宏只负责选类；缺少组员符号时只能先记录对象编译通过。业务路径没跑过，就不能在输出中宣称整机通过。

## 第 3 轮：迁移前序实验，避免拆散 COW 和进程生命周期

### 学生提问

> 我发现 `proc.c` 和 `pmm.c` 有很多旧实验标记，Lab5 又已经跑过了。我能不能把旧文件直接复制过来？请按代码依赖给我一张迁移表，解释为什么 COW 不能只搬 `copy_range()`，以及怎样避免覆盖 Lab6 的调度入口。能不能也给出一套能和 A 的最后提交逐文件核对的方法？

### AI 回答

逐块移植。Lab5 版本能工作，并不意味着它的同名文件满足 Lab6 的约定。最容易被整文件覆盖丢掉的是 `proc.h` 的调度字段、`init.c` 中先于进程创建的 `sched_init()`、`sched.c` 的策略调度接口，以及 Lab6 保留的 `lab6_set_priority()`。

| 依赖次序 | 文件 | 恢复内容与核对点 |
| --- | --- | --- |
| 1. 物理内存 | `kern/mm/default_pmm.c`、`pmm.c`、`pmm.h`、`mmu.h` | 恢复 First-Fit 及管理器注册、`page_init()`、页映射增删、引用计数、`print_pgdir()` 和 `PTE_COW`；保留教师的分配和页表自检，沿用空页表整表核查之后才释放的做法。 |
| 2. 用户地址空间 | `kern/mm/vmm.c`、`vmm.h`、`kmalloc.c` | 接回 `dup_mmap()` 和 `resolve_cow_write()` 及声明，保留小块分配器在后备页完全空闲时归还物理页的修正。 |
| 3. 进程创建与回收 | `kern/process/proc.c`、`switch.S` | 恢复 `proc_run()`、`kernel_thread()`、`copy_mm()`、`copy_thread()`、ELF 装载、`do_fork/wait/exit` 等及切换汇编。ELF 是用户程序镜像格式。子进程要等内核栈、地址空间、返回现场和进程关系都就绪，才可由 `wakeup_proc()` 发布。保留 Lab6 的设优先级函数。 |
| 4. 异常入口和返回 | `kern/trap/trapentry.S`、`trap.c` | 恢复保存、恢复现场并执行 `sret` 的路径；用户 `ecall` 分发前将 `epc` 加 4；COW 写缺页成功时不加 4，要重试同一次写入。 |
| 5. 启动和调度 | `kern/init/init.c`、`kern/schedule/sched.c`、`default_sched.h` | 补 `sched.h` 声明，保留先 `sched_init()` 后 `proc_init()` 的顺序；保留框架入口并完成策略接入。 |

**COW 是整条路径。** 普通 `fork` 时，`copy_mm()` 建立子进程自己的地址空间，并调用 `dup_mmap()`。它通过 `copy_range()` 让子页表先映射相同的物理页；原来可写的映射清掉 `PTE_W` 并打上软件的 `PTE_COW` 标记，物理页引用计数随着新映射增加。只有全部子映射成功后，才把父进程的相应页表项也改成只读 COW，并刷新父进程旧的翻译缓存。这样，创建到一半失败时，只回收子地址空间；父进程也不会因失败的 fork 被提前改写权限。

后续哪个进程先写，哪个先遇到写缺页。用户写入走 `exception_handler()` 的 `CAUSE_STORE_PAGE_FAULT`，在锁住地址空间后由 `resolve_cow_write()` 检查区域和映射权限。若仍有多个引用，就分配并复制一页，替换写入者的页表映射；若只剩一个引用，则原地清掉 COW、恢复可写。`do_wait()` 将退出码写回用户地址时，内核可能通过自己的物理页别名复制，不能依赖用户态 PTE 自动触发同一个缺页，因此写回辅助函数也必须先处理 COW 页。真正的只读页不能恢复可写；`CLONE_VM` 共享整个地址空间，与普通 fork 共享物理页的方式不同。只迁移 `copy_range()` 会漏掉至少一个处理方。

**进程管理也要一起核对。** 等待的父进程设置 `PROC_SLEEPING` 后交出 CPU；子进程退出设置 `PROC_ZOMBIE`、保存退出码并唤醒父进程，父进程才负责回收子进程的内核栈和 PCB。这时 `schedule()` 必须识别二者都不能继续运行。真正切换时 `proc_run()` 更新 `current`、必要时更换页表并刷新 TLB（地址翻译缓存），再由 `switch_to()` 保存和恢复内核上下文。后面第 4–8 轮给出调度相关的核心代码。

本次实验结束后已将 A 的完整源码保存在 `5771f47`，复现者可以用 Git 查看完整迁移而无需逐段手抄。下面命令只读取两个提交，并导出一份**包含学号标记**的完整差异：

```bash
git --no-pager diff --stat 74495f1 5771f47
git --no-pager diff 74495f1 5771f47 -- kern/process/proc.c kern/mm/vmm.c
mkdir -p "$HOME/lab6-a-logs"
git diff --binary 74495f1 5771f47 -- > "$HOME/lab6-a-logs/lab6-a-submitted.patch"
```

该差异是完整的实现附件来源；要试着重现应用，先在临时目录解压教师包，进入含 Makefile 的 `lab6_new/`，确认没有改动，再用 `git apply --check` 和 `git apply`。不要在已含 `5771f47` 的共享工作树上再打一次补丁。手工练习时可对照上述差异逐个迁移；真实提交中，中间有些函数除了补空还需要适配，不能只按注释机械粘贴。

## 第 4 轮：更新 alloc_proc，新进程该初始化什么？

### 学生提问

> 已经找到了 `kern/process/proc.h` 里的六个字段。既然 `memset()` 已经把 PCB 清零，我是不是可以省略 `list_init()`？为什么我不能在 `alloc_proc()` 里直接把进程设为 RUNNABLE，然后调用 enqueue？请按照教师标号给出完整函数，并解释优先级和时间片初值。

### AI 回答

清零可以给部分数值提供默认值；对于循环双向链表节点，空节点需要把前后指针初始化为自己，这与一对空指针不同。斜堆节点用 `skew_heap_init()` 以其接口表达“节点还没有父、左、右连接”。此时 PCB 只分配了一个记录对象，PID、内核栈和首次执行现场可能还不存在。如果现在就入队，调度器可能选到一个没有可恢复执行位置的对象。实际入队由后续 `do_fork()` 完成进程登记后调用 `wakeup_proc()` 触发。

```c
//lab6 function1-1 2412082 update alloc_proc
static struct proc_struct *
alloc_proc(void)
{
    struct proc_struct *proc = kmalloc(sizeof(*proc));
    if (proc != NULL) {
        memset(proc, 0, sizeof(*proc));
        proc->state = PROC_UNINIT;
        proc->pid = -1;
        proc->pgdir = boot_pgdir_pa;
        list_init(&proc->list_link);
        list_init(&proc->hash_link);

        proc->rq = NULL;
        list_init(&proc->run_link);
        proc->time_slice = 0;
        skew_heap_init(&proc->lab6_run_pool);
        proc->lab6_stride = 0;
        proc->lab6_priority = 1;
    }
    return proc;
}
```

| 字段 | 读法 |
| --- | --- |
| `rq = NULL` | “没有归属队列”。策略入队成功后再设置它。 |
| `run_link` | 专门挂在就绪链表上的节点，与全体进程登记用的 `list_link` 分开。 |
| `time_slice = 0` | 还未获得一次调度的时间配额，RR/Stride 可在入队时按策略补给；A 不把一种算法的配额写死在创建代码中。 |
| `lab6_run_pool` | 当前进程自带的斜堆节点，不是整条队列的斜堆根。 |
| `lab6_stride = 0` | 初始累计值；后续由 Stride 选人时按权重更新。 |
| `lab6_priority = 1` | 默认非零权重。权重传进策略后会影响步长分母，因此正常初值不能是 0。算法仍应处理异常权重这一边界。 |

这段直接放回 `proc.c` 对应位置，不要在相同文件再定义一遍。原有 Lab5 注释仍保留；按手册替换的是 Lab6 对应的 `YOUR CODE`。核对 `do_fork()`：失败分支应在登记前释放资源；成功分支应先完成栈和现场，再登记父子关系，最后唤醒。这样可以从控制流证明 `alloc_proc()` 不会提前入队。

## 第 5 轮：时钟中断到了，是不是应该马上 schedule？

### 学生提问

> Lab5 会用时间片倒数设置重调度标记。现在我补 `kern/trap/trap.c`，是不是时钟中断一来就直接调用 `schedule()`，才能保证死循环不会霸占 CPU？请给出和本次实现一致的 `interrupt_handler()`，再解释 `current`、idle、用户态中断和内核态中断各自怎么走。

### AI 回答

时钟中断是让调度器知道“又过去一个节拍”的入口。RR 需要等时间片耗尽才请求重调度，非抢占 FIFO/SJF 则通常不会因时钟到来要求切换。若通用的中断处理每次都直接调度，这几种策略便失去控制调度时机的能力。让中断处理做三件事：**重设下一次中断、计数、通知当前策略**。

```c
//lab6 function1-2 2412082 update interrupt_handler
void
interrupt_handler(struct trapframe *tf)
{
    const uintptr_t interrupt_bit =
        (uintptr_t)1 << (sizeof(uintptr_t) * 8 - 1);
    uintptr_t cause = tf->cause & ~interrupt_bit;

    switch (cause) {
    case IRQ_S_TIMER:
        clock_set_next_event();
        ticks++;
        if (ticks % TICK_NUM == 0) {
            print_ticks();
        }
        if (current != NULL) {
            sched_class_proc_tick(current);
        }
        break;

    case IRQ_S_SOFT:
        clear_csr(sip, MIP_SSIP);
        break;

    case IRQ_S_EXT:
        cprintf("Supervisor external interrupt\n");
        break;

    default:
        cprintf("Unhandled interrupt: cause %lu\n", (unsigned long)cause);
        print_trapframe(tf);
        break;
    }
}
```

该代码保留了软件中断清除 pending 位、外部中断和未知中断分支。外部中断分支在这里仅保留诊断入口，用不上它来证明完成了某种设备中断应答。时钟分支继续安排下一次事件；只有打印计数而不重设，后续调度依赖的节拍可能不会持续发生。源代码中 `TICK_NUM` 是日志间隔；`MAX_TIME_SLICE` 是单次时间片上限，两者不是同一个量。

- **当前进程是普通进程：** `sched_class_proc_tick()` 转给当前策略的 `proc_tick()`。RR/Stride 可递减 `time_slice`，耗尽时置 `need_resched`。
- **当前进程是 idle：** 公共包装直接置 idle 的 `need_resched`，交给空闲循环去检查；idle 不走普通策略的时间片与运行队列。
- **当前进程不存在：** 不调用 tick 适配函数，避免解引用空指针。
- **从 U 态陷入：** `trap()` 保存旧的 `current->tf`，临时挂接本次现场并分发，之后恢复旧指针。若将返回用户态且当前进程没有退出标记，需要调度时才调 `schedule()`；若被标记退出，则走 `do_exit(-E_KILLED)`。因此，用户态时钟节拍引发的切换在这一后处理路径进行。
- **从 S 态陷入：** 仍可计时、设置标记，但这条 trap 返回路径不会因此强制抢占正在执行的任意内核代码。阻塞、退出和空闲循环有各自的显式调度入口。

因此，一个不断在用户态循环的进程能被 RR/Stride 的时间片驱动让出；一个仅在 S 态连续运行的实验线程，需要显式安全检查点才能观测相应策略的轮转。准备 Challenge 1 负载时，这个区别会直接影响实验结论。

## 第 6 轮：读懂调度类、就绪队列，以及启动为何先初始化调度器

### 学生提问

> 我看到了 `run_list`、`run_link`、`lab6_run_pool` 和旧代码的 `proc_list`，但分不清它们是装进程的列表还是进程自己的一部分。请按“开机后 init 第一次被选中”的顺序讲一下，并对照我的 Lab5 代码说明变化。每个 `sched_class` 回调是由谁在什么时候调用的？

### AI 回答

先把三种对象分开。**PCB**（`struct proc_struct`）是某个进程的记录，其中的 `list_link`、`run_link`、`lab6_run_pool` 都是该进程自身携带的节点，可以分别挂到不同容器。**运行队列**（`struct run_queue`）是调度器维护的总入口，含链表头 `run_list`、斜堆根 `lab6_run_pool`、`proc_num` 和时间片上限 `max_time_slice`。队列内的 `lab6_run_pool` 是斜堆根指针，PCB 中同名字段才是进程自己的节点。**调度类**（`struct sched_class`）则是一组对队列和进程执行操作的函数指针，供公共代码调用。

`proc_list` 依然是进程登记用的全局链表，等待、退出的普通进程可能仍登记在这里；在 Lab6 中，真正等待 CPU 的候选者放入运行队列。正在运行的普通进程可以保持 `PROC_RUNNABLE` 状态，但已经从就绪队列移出，因此“状态可运行”和“当前正在排队”要分别判断。一个已经被选中、正在占用 CPU 的进程正是两者不同的例子。

| 观察点 | 本组 Lab5（`f6241c4`） | Lab6 A 实现 |
| --- | --- | --- |
| 调度对象来源 | 没有单独的 `struct run_queue`；循环扫描 `proc_list`，挑第一个可运行进程 | 用当前策略维护专门的就绪队列，`schedule()` 不扫描进程登记表 |
| 时间片 | `sched_tick()` 使用全局 `ticks_left`，旧版每次选定后重设 `ROUND_ROBIN_TICKS` | 每个进程带 `time_slice`，由策略处理；启动向运行队列提供 `MAX_TIME_SLICE`（骨架为 5 个 tick） |
| 队列组织 | 登记链表和选择顺序绑定 | RR 可用链表尾入头取；Stride 可用斜堆找累计值最小者。两个字段共存，当前策略只维护自己使用的结构 |

| 回调 | 由谁调用 | 作用 |
| --- | --- | --- |
| `init(rq)` | `sched_init()` | 初始化当前策略使用的数据结构 |
| `enqueue(rq, proc)` | `wakeup_proc()` 或 `schedule()` 的包装 | 把就绪进程加进算法队列，维护节点、归属及计数 |
| `pick_next(rq)` | `schedule()` | 选一个候选者，空队列时返回 `NULL`，不移除节点 |
| `dequeue(rq, proc)` | `schedule()` 选中普通进程后 | 摘除该节点并更新归属和计数 |
| `proc_tick(rq, proc)` | 时钟中断经 `sched_class_proc_tick()` | 对当前运行者处理一个 tick，必要时请求调度 |

启动时，`kern_entry` 准备启动页表和栈并转入 `kern_init()`。内核初始化设备、内存和 trap 后，执行 `vmm_init() → sched_init() → proc_init() → clock_init() → intr_enable() → cpu_idle()`。在 `sched_init()` 内先选中一个类，把 `rq` 指向静态运行队列，填时间片上限，调用选中类的 `init()`，并打印类名。若选的是 `default_sched_class`，之后对 `sched_class->enqueue` 等的调用才会执行 RR 的回调（B 提供定义）。

`proc_init()` 把 PID 0 的 idle 设为当前进程，再通过 `kernel_thread()` 创建 PID 1 的 init。创建的末尾会调用 `wakeup_proc(initproc)`，把 init 放进已初始化的队列。进入 `cpu_idle()` 时，idle 的 `need_resched` 已经被设为 1；第一轮 `schedule()` 会尝试回队 idle，但包装层将其跳过，随后选中 init、把 init 出队并切换。若颠倒 `proc_init()` 与 `sched_init()`，创建 init 时就可能调用尚不存在的队列或函数指针。

函数指针的价值正体现在这里：换策略时只换类对象和队列实现；子进程如何创建、如何唤醒以及首次如何切换，仍是同一条链路。

## 第 7 轮：补 schedule，并用边界情况验收代码

### 学生提问

> 我准备把 `schedule()` 写成“从队列拿一个进程出来运行”。可是旧进程什么时候放回？如果它已经睡眠了、退出了，或者选出来的还是它自己呢？请给出可以直接放到 `kern/schedule/sched.c` 填空处的完整实现，走一遍具体队列例子，并解释为什么关中断和恢复中断都必须做。

### AI 回答

先记住普通进程有两种位置：**正在 CPU 上运行**，或**在就绪队列里等候**。开始选人时，仍可运行的当前普通进程要重新成为候选者；已经阻塞、退出的当前进程没有运行资格。选中的普通进程必须从队列摘下，才能转到“运行中”的位置。教师骨架已经给了 `sched_class_enqueue()`、`sched_class_pick_next()`、`sched_class_dequeue()`，直接使用它们。

```c
//lab4 请补充你在lab4中的代码
void schedule(void)
{
    bool intr_flag;
    local_intr_save(intr_flag);

    current->need_resched = 0;
    if (current->state == PROC_RUNNABLE) {
        sched_class_enqueue(current);
    }

    struct proc_struct *next = sched_class_pick_next();
    if (next != NULL) {
        sched_class_dequeue(next);
    } else {
        next = idleproc;
    }

    next->runs++;
    if (next != current) {
        proc_run(next);
    }
    local_intr_restore(intr_flag);
}
```

`sched_class_enqueue()` 的第一层检查会屏蔽 idle，所以这段不必额外给 idle 建一条队列。`wakeup_proc()` 由骨架提供：目标还不可运行时才把它设为 `PROC_RUNNABLE`、清除等待原因；若目标不是当前进程再让它入队。已经可运行的对象不会再次入队；试图唤醒僵尸会触发断言。策略的 `dequeue()` 应维护 `rq` 和 `proc_num`；框架在成功选到候选者后统一调用它。否则，一次 `pick_next()` 自行删除加上框架再删一次，会破坏链表或计数。

以 RR 链表为例，每个方括号中的名字按队首到队尾排序：

| 场景 | 进入时 | 执行后应满足 |
| --- | --- | --- |
| 正在运行 P，Q、R 已就绪 | 当前 P，队列 `[Q, R]` | P 回队成 `[Q, R, P]`，选 Q 并出队，最终运行 Q，队列 `[R, P]` |
| P 因等待子进程阻塞 | P 已是 `PROC_SLEEPING`，队列 `[Q]` | 不将 P 回队；选 Q、出队，之后靠事件唤醒 P |
| P 已退出 | P 是 `PROC_ZOMBIE` | 不将 P 回队，保留它的回收信息，由父进程回收 |
| 只剩当前 P 可运行 | 正在跑 P，队列空 | 回队后又选回 P，并出队；`runs` 增加，但不调用 `proc_run()` |
| 没有任何可运行的普通进程 | 当前已阻塞，队列空 | `pick_next()` 返回空，选择 idle，不对它调用 `dequeue()` |

在当前单核实现中，保存并关闭本地中断保护“回队、选中、出队”这组操作与队列状态。恢复的是**调用前的状态**：例如 `do_wait()` 进入时已经关闭中断，`schedule()` 就不能擅自把中断打开。实际切换发生在 `proc_run()` 里的 `switch_to()`；旧进程之后再次被选中时，会从它保存的内核执行位置继续，最终走到自己的恢复中断路径。关闭本地中断不能保护另一颗 CPU 的并发访问，这段不应宣称支持多核。

把第 5–7 轮串起来，运行时的主要调用顺序如下：

```mermaid
flowchart TD
    T["时钟中断：重设定时器并计数"] --> C["调度包装处理一个 tick"]
    C --> D{"当前是 idle？"}
    D -- "是" --> I["空闲循环检查标记"]
    D -- "否" --> P["策略判断是否设置重调度标记"]
    P --> U{"用户返回路径需要调度？"}
    U -- "否" --> R["继续当前进程"]
    U -- "是" --> S["schedule：关中断、清标记"]
    I --> S
    B["等待阻塞或退出"] --> S
    S --> E["仍可运行的普通进程回队"]
    E --> K{"pick_next 有候选？"}
    K -- "是" --> O["dequeue 普通候选"]
    K -- "否" --> F["选择 idle"]
    O --> N{"候选与当前不同？"}
    F --> N
    N -- "是" --> X["proc_run 切换上下文"]
    N -- "否" --> Z["保持原上下文"]
```

图中用户态已被标记退出的情形另走 `do_exit()`。用户主动 `yield` 也可以通过设标记触发调度，即使算法没有用完当前进程的配额。

## 第 8 轮：给 Challenge 1 留入口，怎样确认 FIFO、SJF 真能接入？

### 学生提问

> FIFO 和 SJF 是 B、C 后面才写。我现在只负责接入，应该改哪些文件、写什么代码？如果现在就加宏，会不会导致编译失败？SJF 的长度估计能不能直接用 `lab6_priority`，如果不能，怎样保证它在第一轮调度前就有值？再帮我给 B/C 写清楚测试约定。

### AI 回答

在 `kern/schedule/default_sched.h` 原有头文件保护内保留前两个声明，并加入后两个声明：

```c
extern struct sched_class default_sched_class;
extern struct sched_class stride_sched_class;
extern struct sched_class fifo_sched_class;
extern struct sched_class sjf_sched_class;
```

在 `kern/schedule/sched.c` 保留现有的 `timer_list`、`__rq` 和其他辅助函数，用以下实现替换原 `sched_init()`：

```c
void sched_init(void)
{
    list_init(&timer_list);

#if (defined(LAB6_SCHED_RR) + defined(LAB6_SCHED_STRIDE) + \
     defined(LAB6_SCHED_FIFO) + defined(LAB6_SCHED_SJF)) > 1
#error "Select at most one Lab6 scheduling policy"
#endif
#if defined(LAB6_SCHED_STRIDE)
    sched_class = &stride_sched_class;
#elif defined(LAB6_SCHED_FIFO)
    sched_class = &fifo_sched_class;
#elif defined(LAB6_SCHED_SJF)
    sched_class = &sjf_sched_class;
#else
    sched_class = &default_sched_class;
#endif

    rq = &__rq;
    rq->max_time_slice = MAX_TIME_SLICE;
    sched_class->init(rq);
    cprintf("sched class: %s\n", sched_class->name);
}
```

`extern` 只声明“这个类对象由别的源码定义”。未启用某个宏时，预处理会排除对应引用；启用后即使 `sched.c` 仍能单独编译成功，完整链接也需要对应类的真实定义。默认 RR 本身也需要 B 提供定义。A 阶段不应为消除链接错误而创建空算法或空系统调用。B/C 集成后，若小组把最终默认改成 Stride，应加上显式 `LAB6_SCHED_RR` 分支，让指定 RR 的构建仍选 RR。多个宏同时存在直接报错，避免“命令声称测一种，实际选了另一种”。

FIFO 和 SJF 均采用非抢占教学版本：收到 tick 时仍正常计时，但不会仅因片耗尽就把正在运行的普通进程换下。遇到主动让出、阻塞或结束仍由公共框架选下一个。B 的 FIFO 按实际入队顺序选；C 的 SJF 按预计 CPU 作业长度选，相同估计值按入队顺序。长度不是 Stride 权重：权重增大表示长期应获得更大 CPU 份额，长度增大表示本次预计工作更多，混用会让两种策略与实验含义都变得不清楚。

如果 B/C 约定用 PCB 字段，就一起确定字段类型、单位和缺省值，再由 A 接入 `proc.h` 和 `alloc_proc()`；基准在该进程第一次 `wakeup_proc()` 入队前提交这个估计。若让子进程等到第一次获得 CPU 才设置，首轮挑选已经发生，不能证明正确选择了最短作业。同样，若用基准独立元数据，应保证第一次挑选前可查找。A 的 `5771f47` 留了策略入口，还没有加入长度字段。

可以先把验收约定交给 B/C：

- 所有策略用同一负载和计时方法，并明确记录实际启用的类名。同一批长、短、中作业若在首次调度前都已入队，FIFO 预期按入队顺序运行，SJF 预期短、中、长；若短作业在长作业已运行后才到，非抢占 SJF 不应中断长作业。
- 用有限计算量、相同到达条件比较响应时间（首次执行减首次就绪）、周转时间（完成减首次就绪）和实际切换次数。不要用 PCB 的 `runs` 统计值直接当作切换数；可在实际 `next != current` 的路径取证，并统一是否计入 idle。每种配置建议至少重复三次。
- 设计等长同时就绪、长作业先入队且短作业在首轮前已就绪、长短分批到达三个场景。准备内核线程负载时，给 RR/Stride 一致的安全检查点响应标记；不要让 FIFO/SJF 受到人为定期让出的影响。教师 `priority` 用例用于观察 Stride 权重效果，另用有限作业测试非抢占算法。

## 第 9 轮：审查 AI 给出的代码，哪里可能出现真问题？

### 学生提问

> 代码已经能拼起来了，但老师还要求写 AI 辅助过程中发现的 bug 或问题。我不知道怎样审查生成结果。请根据我们这份源码给我列几个真实可核对的风险、具体触发条件、修法和验证方法。尤其是为什么骨架的 `print_ticks()` 要改，改掉 panic 会不会等于改了评分？

### AI 回答

按“触发条件 → 可见影响 → 修复 → 如何验证”逐项查。没有真实运行失败的记录，就写成源码检查发现的风险或预期复现，而不是写成已经发生的故障。

| 从源码可核对的问题 | 触发条件和影响 | 本次处理、验证层次 |
| --- | --- | --- |
| 调度框架被旧逻辑覆盖 | 把 Lab5 的 `schedule()` 整段移来，遍历的是 `proc_list`；策略即使定义好了，也不会按自己的队列选人 | 保留骨架的入队和 tick 包装，只用当前类 `pick_next/dequeue`。通过差异核对调用链；实际选人需在 QEMU 观察。 |
| 链表节点或进程状态提前发布 | 用清零指针代替 `list_init()`，或者栈与返回现场没准备好就入队；可能在操作链表或首次切换时失败 | 初始化节点，并让 `do_fork()` 在登记之后唤醒；用 PCB 代码和创建顺序核对。 |
| 在时钟中断里硬编码 RR | 每次 tick 直接调度或给所有普通进程无条件置重调度标记，FIFO/SJF 即使声明非抢占也无法自行决定 | 统一通知策略，普通用户态在退出 trap 的安全位置处理标记；阶段编译只能检查代码接口，非抢占需用扩展负载验证。 |
| 队列和计数不同步 | 策略在 `pick_next()` 中先删了候选者，`schedule()` 又 `dequeue()` 一次 | 约定选择不出队；由策略的 `dequeue()` 真正摘除并清 `rq`。用两进程和仅一个进程两种场景查计数。 |
| 地址空间回收不完整 | 只移植 `copy_range()`，漏掉权限处理、内核写回或退出回收；也可能释放仍有其他映射的页表 | 成套迁移 COW、引用计数、空表判断和小块分配器回收；联合版本用 fork/退出回收和父子写隔离核对。 |
| 评分构建在用例还没结束时中止 | 原骨架 `DEBUG_GRADE` 下的 `print_ticks()` 在打印第 100 tick 时主动 panic。教师 `user/priority.c` 的结束条件需要计时超过 2000 ms。旧的提前停止路径与运行到完成的流程不一致 | 将时钟打印保留为普通日志；评分构建在 `init_main()` 完成等待回收和空闲页检查之后进入 `kmonitor(NULL)`，对应根目录 `tools/grade.sh` 默认的 `readline` 断点。教师断言、打分条件和注入脚本本身没有改动。 |

评分相关代码的关键位置是：

```c
/* kern/trap/trap.c：由时钟分支按 TICK_NUM 的间隔调用。 */
static void print_ticks(void)
{
    cprintf("%d ticks\n", TICK_NUM);
}
```

```c
/* kern/process/proc.c 的 init_main() 内：
 * 在等待、内存核对通过后；后面仍保留 init 的循环。
 */
cprintf("init check memory pass.\n");
#ifdef DEBUG_GRADE
kmonitor(NULL);
#endif
```

这保留了评分器观察点，也让程序必须先走完整的生命周期路径才能打印成功标记。不能用它替代实际评分结果。本文的实际终端输出在后续仅证明对象编译通过；旧 panic 的风险由源码和评分脚本核对得出。

## 第 10 轮：应用补丁，亲手验证自己的 A 实现

### 学生提问

> 我仍在 `lab6` 的骨架 `74495f1`，补丁已经下到 Windows。刚运行 `git apply --check "$A_PATCH" && git apply "$A_PATCH"`，没有打印任何内容，怎么确认不是没生效？我只想检查我的 A 内容，应该编译哪些文件？日志怎么留，怎样防止 `tee` 把失败误显示成成功？

### AI 回答

`git apply` 成功时通常静默。传进 WSL 的路径要使用 `/mnt/c/...` 并加双引号。尚未应用的人可先运行 `git apply --stat "$A_PATCH"` 看范围，然后 `git apply --check "$A_PATCH" && git apply "$A_PATCH"`；你已经运行过一次，直接检查差异：

```bash
git status -sb
git --no-pager diff --stat
git --no-pager diff -- kern/init/init.c kern/schedule/sched.c
```

预期是 A 相关的 14 个受跟踪文件出现修改，与旧日志的未跟踪状态分开。没有 `kern/syscall/`、`user/libs/`、具体 RR/Stride 策略和评分工具的改动。若 `--check` 报错，先核对是否已应用、目标文件已改或基线不是同一份骨架；不要用强制应用把失败分块塞进当前工作树。应用前可用上一轮的提交差异核对正确版本。

然后补学号和验证对象。下面 `sed` 只替换两处 `lab6 function1-[12]` 后的 `YOUR CODE`，不会修改组员负责的 `function2`、`function3` 标记。

```bash
sed -i 's/\(lab6 function1-[12]\) YOUR CODE/\1 2412082/' \
  kern/process/proc.c kern/trap/trap.c
grep -n 'lab6 function1-' kern/process/proc.c kern/trap/trap.c
git diff --check

export PATH="$HOME/OSopt/riscv/bin:$PATH"
command -v riscv64-unknown-elf-gcc
mkdir -p "$HOME/lab6-a-logs"
set -o pipefail

make -j2 \
  obj/kern/init/init.o \
  obj/kern/mm/default_pmm.o obj/kern/mm/kmalloc.o \
  obj/kern/mm/pmm.o obj/kern/mm/vmm.o \
  obj/kern/process/proc.o obj/kern/process/switch.o \
  obj/kern/trap/trap.o obj/kern/trap/trapentry.o \
  obj/kern/schedule/sched.o 2>&1 | tee "$HOME/lab6-a-logs/a-objects.log"
lab6_a_build_status=$?
printf 'A 对象编译退出码：%s\n' "$lab6_a_build_status"
```

`tee` 把终端输出和日志同时留存；Bash 如果不启用 `pipefail`，可能只返回最后一个程序 `tee` 的状态。上面的写法启用后，只要构建或写日志任何一环失败，整条管道就不会显示为成功。退出码要紧接着保存。交叉编译对象成功意味着编译器能处理这批 C 和汇编，它没有执行最终链接，也没有执行镜像。

| 看到的现象 | 如何判断 |
| --- | --- |
| 交叉编译器查不到 | 检查 WSL 当前终端的 `PATH` 以及实际安装目录，再开始编译。 |
| 对象编译时出现 `implicit declaration` 或类型不匹配 | 检查函数声明与相应头文件。例如 `init.c` 应包含 `sched.h`；COW 跨文件调用要核对 `pmm.h`、`vmm.h`。 |
| 整体链接才出现 `undefined reference` | 先查符号属于哪一模块。若为 `syscall`、`default_sched_class` 或选中的扩展类，确认 B/C 对应实现是否已合入；这与对象编译是否成功是两层问题。 |
| 日志只写 `up to date` | 说明 Make 复用了已有对象；若要确认全新编译，从 `make clean` 后重跑这批目标。 |
| 打开 `git diff` 后停在一屏 | 这是分页器，按 `q` 退出再输入命令；用 `git --no-pager diff` 可直接输出。 |

**实际记录：** 用户 WSL 终端显示交叉编译器位于 `/home/gjhjz/OSopt/riscv/bin/riscv64-unknown-elf-gcc`；两处标记完成替换，`git diff --check` 和随后暂存检查无输出。这次构建打印 10 条编译记录，对象编译退出码为 0，日志保存在本人环境的 `~/lab6-a-logs/a-objects.log`。这部分未记录 Lab6 整体链接、QEMU 或评分通过。

## 第 11 轮：A 已提交，等 B/C 后如何复测并写清结论？

### 学生提问

> 对象编译已经退出 0。我怎么只提交 A 的变更、交接给 B，并写清楚我现在是否可以声称 Challenge 1 已完成？另外请给一套等组员合入之后能直接使用的检查命令，指出哪些是当前实测、哪些只是以后要做的。教师评分通过后还需要测什么？

### AI 回答

在当前 `lab6` 阶段，暂存区只需包含 A 负责的改动。下面是当时实现提交的步骤；**当前已有 `5771f47` 的人不用再执行这次代码提交**。

```bash
git add -- kern/init/init.c kern/mm kern/process/proc.c kern/process/switch.S \
  kern/trap/trap.c kern/trap/trapentry.S \
  kern/schedule/sched.c kern/schedule/default_sched.h
git diff --cached --check
git --no-pager diff --cached --stat
git status --short
git commit -m "feat(lab6): port process foundations and wire the scheduler core"
git push origin lab6
git log -1 --oneline
```

**实际记录：** 提交为 `5771f47`，包含 14 个文件，终端最终显示 `HEAD -> lab6, origin/lab6`，说明已推送。在 A 的交接点，可以声称“Challenge 1 的公共接入代码完成”，不能声称 FIFO、SJF 都能启动或已经做完定量对照。发送给 B 的信息应该包含：该提交号、10 个对象编译已过、阶段默认是 RR、需要保留 Lab6 的计时和优先级接口、`pick_next()` 只选不删。B 在其仓库 `git switch lab6` 与 `git pull --ff-only origin lab6` 后，接回调用接口、实现 RR/FIFO；随后交给 C 写 Stride/SJF。若需 A 修改公共入口或 SJF 字段，组员先推送并交还操作。

**以下为组员合入后的复测方案。** 等具备对应类及用户接口后，先记录完整版本和工具路径，再跑普通用户程序：

```bash
git switch lab6
git pull --ff-only origin lab6
git status -sb
git rev-parse HEAD

export PATH="$HOME/OSopt/riscv/bin:$HOME/OSopt/qemu/bin:$PATH"
command -v riscv64-unknown-elf-gcc qemu-system-riscv64
mkdir -p "$HOME/lab6-a-logs"
set -o pipefail

make clean && DEFS=-DLAB6_SCHED_RR make build-hello && \
  make qemu 2>&1 | tee "$HOME/lab6-a-logs/rr-hello.log"

make clean && DEFS=-DLAB6_SCHED_RR make build-forktest && \
  make qemu 2>&1 | tee "$HOME/lab6-a-logs/rr-forktest.log"

make clean && DEFS=-DLAB6_SCHED_STRIDE make build-priority && \
  make qemu 2>&1 | tee "$HOME/lab6-a-logs/stride-priority.log"
```

逐条运行，每轮先退出上一轮 QEMU（默认终端模式中先按 `Ctrl+A`，再按 `x`）。`DEFS=... make build-xxx` 是给外层 Make 传环境变量，骨架 `build-%` 会在递归构建中再追加 `TEST`、`TESTSTART` 和 `TESTSIZE`；不要把它改成 `make build-xxx DEFS=...` 覆盖追加逻辑。更换策略先清理旧对象，因为仅修改构建选项未必让 Make 重建已有的 `sched.o`。确认启动日志出现 `sched class: RR_scheduler` 或 `sched class: stride_scheduler`，相应用户程序的通过标记与 `init check memory pass.` 均出现。用户程序已结束，空闲循环仍打印 tick，并不等同于用例失败。Stride 最后输出的计数比例应记录实测，不能预先填成整数权重比。

联合版本保留两类符号后，由组内约定的负责人按默认配置运行原版评分：

```bash
make grade 2>&1 | tee "$HOME/lab6-a-logs/grade.log"
lab6_a_grade_status=$?
printf 'grade exit=%s\n' "$lab6_a_grade_status"
```

运行前退出已有 QEMU。评分会清理普通构建并使用 `/tmp/lab6_grade` 临时副本，避免与其他构建或评分并行。教师脚本通过 `tools/inject.py` 注入 RR/Stride 的测试，另外核对 `priority` 启动、等待及回收的输出；它不能证明 FIFO/SJF 的运行顺序，也不以 `sched result:` 恰好等于权重比为标准。就算拿到满分，还要检查实际使用的策略名和 Challenge 1 的独立对照。

扩展策略要等 B/C 提供同一个实际基准。例如基准若叫 `schedbench`，并被纳入 `user/` 的构建，就可分别执行 `make clean && DEFS=-DLAB6_SCHED_FIFO make build-schedbench && make qemu` 和替换为 `LAB6_SCHED_SJF` 的同一命令；如使用独立脚本或内核线程模式，按组员最终提供的入口执行，不把示例名当作已存在文件。A 的验收重点是空队列回退、阻塞和退出后不回队、四种策略分别可选，B/C 的数据再用于四策略定量报告。需要追踪时，用构建好的普通镜像按教师 `make debug` / `make gdb` 方式连接，观察 `sched_class_proc_tick`、`schedule`、`proc_run`；选择较长的用户负载并排除 idle，短小的 hello 未必耗尽时间片。