#define _POSIX_C_SOURCE 199506L
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
static volatile sig_atomic_t beep_requested = 0;
static volatile sig_atomic_t quit_requested = 0;
static void on_interrupt(int signo)
{
    (void)signo;
    beep_requested = 1;
}

static void on_quit(int signo)
{
    (void)signo;
    quit_requested = 1;
}

int main(void)
{
    struct sigaction action;
    sigset_t signals, wait_mask;
    unsigned long beeps = 0;

    sigemptyset(&signals);
    sigaddset(&signals, SIGINT);
    sigaddset(&signals, SIGQUIT);

    if (sigprocmask(SIG_BLOCK, &signals, &wait_mask) == -1) {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }

    action.sa_mask = signals;
    action.sa_flags = 0;
    action.sa_handler = on_interrupt;
    if (sigaction(SIGINT, &action, NULL) == -1) {
        perror("sigaction SIGINT");
        return EXIT_FAILURE;
    }

    action.sa_handler = on_quit;
    if (sigaction(SIGQUIT, &action, NULL) == -1) {
        perror("sigaction SIGQUIT");
        return EXIT_FAILURE;
    }
    sigdelset(&wait_mask, SIGINT);
    sigdelset(&wait_mask, SIGQUIT);
    puts("Ready: Ctrl+C beeps, Ctrl+\\ exits.");
    fflush(stdout);
    while (!quit_requested) {
        sigsuspend(&wait_mask);
        if (beep_requested) {
            beep_requested = 0;
            if (putchar('\a') == EOF || fflush(stdout) == EOF) {
                perror("stdout");
                return EXIT_FAILURE;
            }
            beeps++;
        }
    }
    printf("\nBeeps: %lu\n", beeps);
    return EXIT_SUCCESS;
}