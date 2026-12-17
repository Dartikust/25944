/* Задача 32: сервер — асинхронный ввод-вывод через POSIX AIO */
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <aio.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "./socket"
#define MAX_CLIENTS 10
#define BUF_SIZE 4096

/* Структура для каждого клиента, чтобы хранить контекст AIO */
struct client_ctx {
    int fd;
    struct aiocb cb;
    char buf[BUF_SIZE];
    int active;
};

static struct client_ctx clients[MAX_CLIENTS];
static int server_fd;

/* Обработчик сигнала завершения AIO-операции */
static void on_aio_complete(int sig) {
    (void)sig;
    /* Просто просыпаемся из pause(), вся логика в главном цикле */
}

/* Обработчик сигналов завершения (Ctrl+C и др.) */
static void on_signal(int sig) {
    (void)sig;
    unlink(SOCKET_PATH);
    exit(EXIT_SUCCESS);
}

/* Запуск асинхронного чтения для клиента */
static void start_aio_read(struct client_ctx *ctx) {
    memset(&ctx->cb, 0, sizeof(ctx->cb));
    ctx->cb.aio_fildes = ctx->fd;
    ctx->cb.aio_buf = ctx->buf;
    ctx->cb.aio_nbytes = sizeof(ctx->buf);
    
    /* Настраиваем уведомление о завершении через сигнал SIGIO */
    ctx->cb.aio_sigevent.sigev_notify = SIGEV_SIGNAL;
    ctx->cb.aio_sigevent.sigev_signo = SIGIO;
    
    if (aio_read(&ctx->cb) == -1) {
        perror("aio_read");
        close(ctx->fd);
        ctx->active = 0;
    }
}

int main(void) {
    struct sockaddr_un addr;
    struct sigaction sa;
    int i;

    signal(SIGPIPE, SIG_IGN);
    unlink(SOCKET_PATH);
    
    /* Обработчики завершения */
    signal(SIGINT, on_signal);
    signal(SIGQUIT, on_signal);
    signal(SIGTERM, on_signal);

    /* Настраиваем обработчик SIGIO для AIO */
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_aio_complete;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    if (sigaction(SIGIO, &sa, NULL) == -1) {
        perror("sigaction SIGIO");
        return EXIT_FAILURE;
    }

    server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd == -1) { perror("socket"); return EXIT_FAILURE; }

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);

    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("bind"); close(server_fd); return EXIT_FAILURE;
    }
    if (listen(server_fd, 5) == -1) {
        perror("listen"); close(server_fd); return EXIT_FAILURE;
    }

    /* Делаем слушающий сокет неблокирующим, чтобы accept не вис */
    int flags = fcntl(server_fd, F_GETFL, 0);
    fcntl(server_fd, F_SETFL, flags | O_NONBLOCK);

    for (i = 0; i < MAX_CLIENTS; i++) clients[i].active = 0;

    printf("Сервер запущен (POSIX AIO). Ожидание на %s...\n", SOCKET_PATH);
    fflush(stdout);

    /* Основной цикл */
    for (;;) {
        /* Ждем сигнала (SIGIO от AIO) */
        pause(); 
        
        /* 1. Проверяем, не пришел ли новый клиент */
        int client_fd = accept(server_fd, NULL, NULL);
        if (client_fd != -1) {
            for (i = 0; i < MAX_CLIENTS; i++) {
                if (!clients[i].active) {
                    clients[i].fd = client_fd;
                    clients[i].active = 1;
                    printf("Клиент %d подключился!\n", i);
                    fflush(stdout);
                    start_aio_read(&clients[i]); /* Запускаем AIO чтение */
                    break;
                }
            }
            if (i == MAX_CLIENTS) close(client_fd);
        }

        /* 2. Проверяем завершившиеся AIO операции */
        for (i = 0; i < MAX_CLIENTS; i++) {
            if (!clients[i].active) continue;

            int err = aio_error(&clients[i].cb);
            if (err == EINPROGRESS) continue; /* Еще читается, пропускаем */

            ssize_t n = aio_return(&clients[i].cb);
            
            if (n > 0) {
                /* Данные получены! Обрабатываем */
                for (ssize_t k = 0; k < n; k++)
                    clients[i].buf[k] = (char)toupper((unsigned char)clients[i].buf[k]);
                
                write(STDOUT_FILENO, clients[i].buf, (size_t)n);
                
                /* Запускаем следующее чтение для этого клиента */
                start_aio_read(&clients[i]);
            } else if (n == 0) {
                /* Клиент отключился */
                printf("Клиент %d отключился.\n", i);
                close(clients[i].fd);
                clients[i].active = 0;
            } else {
                /* Ошибка чтения */
                perror("aio_read error");
                close(clients[i].fd);
                clients[i].active = 0;
            }
        }
    }
    return EXIT_SUCCESS;
}