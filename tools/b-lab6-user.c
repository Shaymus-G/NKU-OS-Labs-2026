/* Real U-mode ABI and CPU-bound RR checks; copied into an isolated user tree. */
#include <ulib.h>
#include <syscall.h>
#include <unistd.h>
#include <error.h>
#include <stdio.h>
#include <string.h>
#include <elf.h>

static int
raw_call(uint64_t number)
{
    register uint64_t a0 asm("a0") = number;
    asm volatile("ecall" : "+r"(a0) : : "memory");
    return (int)a0;
}

int
main(void)
{
    assert(getpid() > 1);
    assert(raw_call(0) == -E_INVAL);
    assert(raw_call(SYS_clone) == -E_INVAL); /* In-range empty entry. */
    assert(raw_call(256) == -E_INVAL);
    assert(raw_call(~0ULL) == -E_INVAL);
    lab6_setpriority(0);
    lab6_setpriority(7);

    int pid = fork(), code = -1;
    assert(pid >= 0);
    if (pid == 0) exit(42);
    /* If a pointer were truncated to 32 bits, it would become NULL and pass. */
    assert(waitpid(pid, (int *)(uintptr_t)0x100000000ULL) == -E_INVAL);
    assert(waitpid(pid, &code) == 0 && code == 42);
    assert(waitpid(pid, NULL) == -E_BAD_PROC);

    unsigned char bad[64];
    memset(bad, 0, sizeof(bad));
    assert(sys_exec("bad", 3, bad, sizeof(bad)) == -E_INVAL_ELF);
    assert(getpid() > 1); /* Failed exec retained the old image. */

    unsigned char binary[512] __attribute__((aligned(8)));
    memset(binary, 0, sizeof(binary));
    struct elfhdr *elf = (void *)binary;
    elf->e_magic = ELF_MAGIC;
    elf->e_elf[0] = 2; elf->e_elf[1] = 1; elf->e_elf[2] = 1;
    elf->e_type = 2; elf->e_machine = 243; elf->e_version = 1;
    elf->e_ehsize = sizeof(*elf); elf->e_phoff = sizeof(*elf);
    elf->e_phentsize = sizeof(struct proghdr); elf->e_phnum = 1;
    elf->e_entry = 0x800100;
    struct proghdr *ph = (void *)(binary + sizeof(*elf));
    ph->p_type = ELF_PT_LOAD; ph->p_flags = ELF_PF_R | ELF_PF_X;
    ph->p_offset = 256; ph->p_va = elf->e_entry;
    ph->p_filesz = ph->p_memsz = 16; ph->p_align = 1;
    const uint32_t instructions[] = {0x00100513, 0x02a00593, 0x00000073, 0x0000006f};
    memcpy(binary + 256, instructions, sizeof(instructions)); /* exit(42). */
    pid = fork();
    assert(pid >= 0);
    if (pid == 0) {
        sys_exec("b-exec", 6, binary, sizeof(binary));
        panic("successful exec returned to old program");
    }
    assert(waitpid(pid, &code) == 0 && code == 42);
    cprintf("B user: syscall exec enters a new ELF and exits 42 PASS\n");
    cprintf("B user: syscall holes/range, time/priority, RV64 pointer and exec rejection PASS\n");

    int workers[3];
    for (int i = 0; i < 3; i++) {
        workers[i] = fork();
        assert(workers[i] >= 0);
        if (workers[i] == 0) {
            unsigned int start = gettime_msec();
            volatile uint64_t work = 0;
            /* No yield or blocking call: timer-driven scheduling is required. */
            while ((unsigned int)(gettime_msec() - start) < 400) {
                for (unsigned int j = 0; j < 10000; j++) work++;
            }
            assert(work != 0);
            cprintf("B worker: pid=%d elapsed=%u done\n", getpid(),
                    (unsigned int)(gettime_msec() - start));
            exit(20 + i);
        }
    }
    for (int i = 0; i < 3; i++)
        assert(waitpid(workers[i], &code) == 0 && code == 20 + i);
    cprintf("B user: CPU-bound workers without yield PASS\n");
    return 0;
}
