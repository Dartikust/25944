#define _DEFAULT_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <termios.h>
#include <errno.h>

static volatile sig_atomic_t beep_count = 0;   /* считает SIGINT */
static volatile sig_atomic_t quit_flag  = 0;   /* выставит SIGQUIT */
static struct termios saved_tio;

static void echoctl_off(void) {
    struct termios t;
    if (tcgetattr(STDIN_FILENO, &saved_tio) == -1) return;
    t = saved_tio;
    t.c_lflag &= ~(tcflag_t)ECHOCTL; /* Отключаем эхо для управляющих символов */
    tcsetattr(STDIN_FILENO, TCSANOW, &t);
}

static void echoctl_restore(void) {
    tcsetattr(STDIN_FILENO, TCSANOW, &saved_tio);
}

static void on_sigint(int sig){
    ssize_t rc;
    (void)sig;
    beep_count++;                                   /* volatile sig_atomic_t */
    rc = write(STDOUT_FILENO, "\a", 1);             /* BEL — безопасно */
    (void)rc;
}

static void on_sigquit(int sig){
    (void)sig;
    quit_flag = 1;          /* печать и восстановление терминала — в main */
}

static void install_handler(int signo, void (*fn)(int), int flags){
    struct sigaction sa;

    memset(&sa, 0, sizeof sa);
    sa.sa_handler = fn;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = flags;
    if (sigaction(signo, &sa, NULL) == -1) {
        perror("sigaction");
        exit(EXIT_FAILURE);
    }
}

int main(void){
    sigset_t block, waitmask;
    install_handler(SIGINT,  on_sigint,  SA_RESTART);
    install_handler(SIGQUIT, on_sigquit, 0);
    
    echoctl_off();
    printf("Ctrl+C - звуковой сигнал\n");
    printf("Ctrl+\\ - программа завершится с подсчётом сигналов\n");
    printf("Ожидаю сигналов...\n");
    fflush(stdout);
    
    sigemptyset(&block);
    sigaddset(&block, SIGINT);
    sigaddset(&block, SIGQUIT);
    if (sigprocmask(SIG_BLOCK, &block, NULL) == -1) {
        perror("sigprocmask");
        echoctl_restore();
        return EXIT_FAILURE;
    }
    
    sigemptyset(&waitmask);          /* пустая маска: ждём любые сигналы */
    while (!quit_flag)
        sigsuspend(&waitmask);       /* атомарно: разблокировать и уснуть */
        
    sigprocmask(SIG_UNBLOCK, &block, NULL);
    echoctl_restore();
    
    printf("\nпрозвучало сигналов: %d\n", (int)beep_count);
    printf("завершена по SIGQUIT\n");
    return EXIT_SUCCESS;
}