#define _POSIX_C_SOURCE 200809L
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static volatile sig_atomic_t beeps = 0;
static volatile sig_atomic_t finished = 0;

static void on_sigint(int signo)
{
    (void)signo;
    beeps++;
    (void)write(STDOUT_FILENO, "\a", 1);
}

static void on_sigquit(int signo)
{
    (void)signo;
    finished = 1;
}

int main(void)
{
    struct sigaction action;
    sigset_t blocked, old_mask;

    sigemptyset(&blocked);
    sigaddset(&blocked, SIGINT);
    sigaddset(&blocked, SIGQUIT);

    if (sigprocmask(SIG_BLOCK, &blocked, &old_mask) == -1) {
        perror("sigprocmask");
        return 1;
    }

    memset(&action, 0, sizeof(action));
    sigemptyset(&action.sa_mask);

    action.sa_handler = on_sigint;
    if (sigaction(SIGINT, &action, NULL) == -1) {
        perror("sigaction SIGINT");
        return 1;
    }

    action.sa_handler = on_sigquit;
    if (sigaction(SIGQUIT, &action, NULL) == -1) {
        perror("sigaction SIGQUIT");
        return 1;
    }

    printf("Press Ctrl+C to beep, Ctrl+\\ to finish.\n");
    fflush(stdout);

    while (!finished)
        sigsuspend(&old_mask);

    sigprocmask(SIG_SETMASK, &old_mask, NULL);
    printf("Total beeps: %d\n", (int)beeps);

    return 0;
}
