/* Copied to user/ only for the Lab7 isolation regression. */
#include <stdio.h>
#include <ulib.h>

static volatile int pages[2048] __attribute__((aligned(4096)));

int main(void)
{
    for (int round = 1; round <= 8; round++) {
        pages[0] = round;
        pages[1024] = 100 + round;
        int pid = fork();
        assert(pid >= 0);
        if (pid == 0) {
            assert(pages[0] == round);
            pages[0] = -round;
            sleep(2);
            assert(pages[0] == -round && pages[1024] == 100 + round);
            exit(30 + round);
        }
        pages[1024] = -round;
        int code = -1;
        assert(waitpid(pid, &code) == 0 && code == 30 + round);
        assert(pages[0] == round && pages[1024] == -round);
    }
    cprintf("COW two-page parent/child isolation x8 PASS\n");
    return 0;
}
