#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <signal.h>
#include <unistd.h>

volatile sig_atomic_t k = 0;
volatile sig_atomic_t done = 0;

void handler(int sig)
{
    if (sig == SIGINT) {
        k++;
        write(STDOUT_FILENO, "\a", 1);
    } else if (sig == SIGQUIT) {
        done = 1;
    }
}

int main(void)
{
    struct sigaction action = {0};
    action.sa_handler = handler;
    sigemptyset(&action.sa_mask);

    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGQUIT, &action, NULL) == -1) {
        perror("sigaction");
        return 1;
    }

    while (!done) {
        sleep(1);
    }

    printf("\nЗвуковой сигнал прозвучал %d раз.\n", (int)k);
    return 0;
}