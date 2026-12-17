#ifndef __EXTENSIONS__
#define __EXTENSIONS__ 1
#endif
#define _POSIX_C_SOURCE 200112L

#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* Счётчик и флаг, используемые обработчиком сигналов. */
static volatile sig_atomic_t count;
static volatile sig_atomic_t finished;

static void on_signal(int signal_number)
{
    if (signal_number == SIGINT) {
        /* Выводим звуковой символ и учитываем его в счётчике. */
        if (write(STDOUT_FILENO, "\a", 1) == 1)
            count++;
    } else if (signal_number == SIGQUIT) {
        /* Сообщаем основному циклу, что нужно завершить работу. */
        finished = 1;
    }
}

int main(void)
{
    struct sigaction action;
    sigset_t blocked;
    sigset_t previous;

    /* Блокируем сигналы на время настройки и проверки флага. */
    sigemptyset(&blocked);
    sigaddset(&blocked, SIGINT);
    sigaddset(&blocked, SIGQUIT);
    if (sigprocmask(SIG_BLOCK, &blocked, &previous) == -1) {
        perror("sigprocmask");
        return 1;
    }

    /* Назначаем общий обработчик для SIGINT и SIGQUIT. */
    memset(&action, 0, sizeof(action));
    action.sa_handler = on_signal;
    action.sa_mask = blocked;
    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGQUIT, &action, NULL) == -1) {
        perror("sigaction");
        return 1;
    }

    /* Во время ожидания разрешаем доставку обоих сигналов. */
    sigdelset(&previous, SIGINT);
    sigdelset(&previous, SIGQUIT);
    /* Ожидаем сигналы до установки флага завершения. */
    while (!finished)
        sigsuspend(&previous);

    /* После SIGQUIT выводим итоговый счётчик. */
    printf("\nBell count: %d\n", (int)count);
    return 0;
}
