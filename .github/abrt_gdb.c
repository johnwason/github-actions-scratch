// LD_PRELOAD: on SIGABRT, let gdb save a backtrace of all threads and a core in the current directory, then die with
// SIGABRT as usual. Only active in processes named java
#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>
static void on_abrt(int s)
{
    static volatile sig_atomic_t once;
    if (__sync_lock_test_and_set(&once, 1)) for (;;) pause();
    char cmd[400];
    snprintf(cmd, sizeof(cmd), "unset LD_PRELOAD; exec gdb -batch -p %d -ex 'set pagination off' -ex 'info threads' "
             "-ex 'thread apply all bt' -ex 'generate-core-file core.%d' > gdb.%d.txt 2>&1", getpid(), getpid(), getpid());
    prctl(PR_SET_PTRACER, PR_SET_PTRACER_ANY);
    pid_t p = vfork();
    if (p == 0) { execl("/bin/sh", "sh", "-c", cmd, (char*)0); _exit(127); }
    if (p > 0) while (waitpid(p, 0, 0) < 0 && errno == EINTR) {}
    signal(SIGABRT, SIG_DFL);
    sigset_t m; sigemptyset(&m); sigaddset(&m, SIGABRT); pthread_sigmask(SIG_UNBLOCK, &m, 0);
    raise(SIGABRT);
}
__attribute__((constructor)) static void init(void)
{
    char n[17] = ""; prctl(PR_GET_NAME, n);
    if (strcmp(n, "java")) return;
    struct sigaction a; memset(&a, 0, sizeof(a)); a.sa_handler = on_abrt; sigaction(SIGABRT, &a, 0);
}
