#include <stdio.h>
#include <signal.h>
#include <unistd.h>

/* Счётчик и флаг завершения. */
volatile sig_atomic_t count = 0;
volatile sig_atomic_t finished = 0;

void handler(int sig) {
    if (sig == SIGINT) {
        signal(SIGINT, handler);
        count++;
        write(STDOUT_FILENO, "\a", 1);
    } else {
        finished = 1;
    }
}

int main(void) {
    signal(SIGINT, handler);
    signal(SIGQUIT, handler);

    /* Ждём SIGQUIT. */
    while (!finished) {
        sleep(1);
    }

    printf("\nBeeps: %d\n", (int)count);
    return 0;
}
