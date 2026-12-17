#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <termios.h>
#include <time.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "./socket"
#define LINE_MAX    4096

static struct termios saved_tio;
static int raw_active = 0;

static void restore_terminal(void){
    if (raw_active){
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved_tio);
        raw_active = 0;
    }
}

static void enable_raw_mode(void){
    struct termios t;
    if (tcgetattr(STDIN_FILENO, &saved_tio) == -1) return;
    t = saved_tio;
    t.c_lflag &= ~(tcflag_t)(ICANON | ECHO | ISIG);
    t.c_cc[VMIN] = 1;
    t.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &t) == -1) return;
    raw_active = 1;
    atexit(restore_terminal);
}

static int write_all(int fd, const char *buf, size_t len){
    size_t done = 0;
    while (done < len) {
        ssize_t n = write(fd, buf + done, len - done);
        if (n == -1) {
            if (errno == EINTR) continue;
            return -1;
        }
        done += (size_t)n;
    }
    return 0;
}

static void sleep_ms(int ms){
    struct timespec ts;
    ts.tv_sec  = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

int main(int argc, char *argv[]){
    // Если аргумент есть - используем его как режим
    const char *mode = (argc > 1) ? argv[1] : "interactive"; 
    const char *name = mode; // Имя клиента для вывода = режим (digits/letters/interactive)
    
    int fd;
    struct sockaddr_un addr;
    char line[LINE_MAX];

    signal(SIGPIPE, SIG_IGN);

    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    memset(&addr, 0, sizeof addr);
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH, sizeof addr.sun_path - 1);

    if (connect(fd, (struct sockaddr *)&addr, (socklen_t)sizeof addr) == -1) {
        perror("connect");
        fprintf(stderr, "Сервер не запущен? Ожидался файл %s\n", SOCKET_PATH);
        close(fd);
        return EXIT_FAILURE;
    }

    // === АВТОМАТИЧЕСКИЙ РЕЖИМ ===
    if (strcmp(mode, "digits") == 0 || strcmp(mode, "letters") == 0) {
        printf("[%s] Автоматическая отправка (30 раз, задержка 100мс)\n", name);
        for (int i = 0; i < 30; i++) {
            int len;
            if (strcmp(mode, "digits") == 0) {
                len = snprintf(line, sizeof line, "[%s] %d\n", name, i);
            } else {
                char ch = 'A' + (i % 26);
                len = snprintf(line, sizeof line, "[%s] %c\n", name, ch);
            }
            if (write_all(fd, line, len) == -1) {
                perror("write");
                break;
            }
            sleep_ms(100);
        }
        close(fd);
        printf("[%s] Готово.\n", name);
        return EXIT_SUCCESS;
    }

    // === ИНТЕРАКТИВНЫЙ РЕЖИМ ===
    int interactive = isatty(STDIN_FILENO);
    if (interactive) enable_raw_mode();

    printf("[%s] Подключено к серверу. Вводите текст (Ctrl+D — выход):\n", name);
    fflush(stdout);

    int skip_esc = 0;
    while (1) {
        size_t linelen = 0;
        int eof = 0;

        if (interactive) {
            printf("> ");
            fflush(stdout);
        }

        while (1) {
            char c;
            ssize_t n = read(STDIN_FILENO, &c, 1);
            if (n == -1) {
                if (errno == EINTR) continue;
                perror("read");
                goto cleanup;
            }
            if (n == 0) { eof = 1; break; }
            if (skip_esc > 0) { skip_esc--; continue; }
            if (c == 27) { skip_esc = 2; continue; }
            if (c == 4) { eof = 1; break; }
            if (c == '\n' || c == '\r') break;
            if (c == 127 || c == 8) {
                if (linelen > 0) {
                    linelen--;
                    if (interactive) { printf("\b \b"); fflush(stdout); }
                }
                continue;
            }
            if (isprint((unsigned char)c)) {
                if (linelen < LINE_MAX - 1) {
                    line[linelen++] = c;
                    if (interactive) { putchar(c); fflush(stdout); }
                }
            }
        }
        if (interactive) printf("\n");
        if (eof && linelen == 0) break;
        if (linelen == 0) continue;
        line[linelen++] = '\n';
        if (write_all(fd, line, linelen) == -1) {
            if (errno == EPIPE) fprintf(stderr, "[%s] Сервер закрыл соединение\n", name);
            else perror("write");
            break;
        }
    }

cleanup:
    close(fd);
    if (interactive) restore_terminal();
    printf("\n[%s] Завершение работы.\n", name);
    return EXIT_SUCCESS;
}