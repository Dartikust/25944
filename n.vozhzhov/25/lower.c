#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <termios.h>
#include <sys/types.h>
#include <sys/wait.h>

#define CHUNK 1024
#define LINE_CAPACITY 4096

// Восстановление терминала при выходе
static struct termios saved_tio;
static int raw_active = 0;

static void restore_terminal(void) {
    if (raw_active) {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved_tio);
        raw_active = 0;
    }
}

static int write_all(int fd, const char *buf, size_t len) {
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

static void child_worker(int rfd) {
    char chunk[CHUNK];
    char line[LINE_CAPACITY];
    size_t linelen = 0;
    ssize_t n;
    printf("[C] запущен\n");
    fflush(stdout);
    for (;;) {
        n = read(rfd, chunk, sizeof chunk);
        if (n == -1) {
            if (errno == EINTR) continue;
            perror("[C] ошибка");
            _exit(EXIT_FAILURE);
        }
        if (n == 0) break; // EOF

        for (ssize_t i = 0; i < n; i++) {
            int up = toupper((unsigned char)chunk[i]);
            if (up == '\n') {
                line[linelen] = '\0';
                printf("[C] получено: %s\n", line);
                fflush(stdout);
                linelen = 0;
            } else if (linelen + 1 < sizeof line) {
                line[linelen++] = (char)up;
            } else {
                line[linelen] = '\0';
                printf("[C] получено: %s\n", line);
                fflush(stdout);
                linelen = 0;
                line[linelen++] = (char)up;
            }
        }
    }
    if (linelen > 0) {
        line[linelen] = '\0';
        printf("[C] получено: %s\n", line);
    }
    fflush(stdout);
    close(rfd);
    _exit(EXIT_SUCCESS);
}

int main(void) {
    int pipefd[2];
    pid_t pid;
    int rc = EXIT_SUCCESS;
    int interactive;

    if (pipe(pipefd) == -1) {
        perror("pipe");
        return EXIT_FAILURE;
    }

    fflush(NULL);

    pid = fork();
    if (pid == -1) {
        perror("fork");
        return EXIT_FAILURE;
    }

    if (pid == 0) {
        close(pipefd[1]);
        child_worker(pipefd[0]);
        _exit(EXIT_FAILURE);
    }

    close(pipefd[0]);
    signal(SIGPIPE, SIG_IGN);

    interactive = isatty(STDIN_FILENO);

    // Если ввод с терминала, включаем raw mode
    if (interactive) {
        if (tcgetattr(STDIN_FILENO, &saved_tio) == -1) {
            perror("tcgetattr");
            return EXIT_FAILURE;
        }
        struct termios t = saved_tio;
        t.c_lflag &= ~(tcflag_t)(ICANON | ECHO); // Отключаем построчный ввод и эхо
        t.c_cc[VMIN] = 1;
        t.c_cc[VTIME] = 0;
        if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &t) == -1) {
            perror("tcsetattr");
            return EXIT_FAILURE;
        }
        raw_active = 1;
        atexit(restore_terminal);
    }

    printf("[P] связь через канал\n");
    printf("[P] текст (пустая строка/Ctrl+D — выход):\n");
    fflush(stdout);

    for (;;) {
        size_t linelen = 0;
        int eof = 0;
        int skip_esc = 0;
        char line[LINE_CAPACITY];

        if (interactive) {
            printf("> ");
            fflush(stdout);
        }

        // Чтение ввода
        while (1) {
            char c;
            ssize_t n = read(STDIN_FILENO, &c, 1);
            if (n == -1) {
                if (errno == EINTR) continue;
                perror("read");
                goto cleanup;
            }
            if (n == 0) { eof = 1; break; }

            // Пропускаем системные последовательности (стрелки и пр.)
            if (skip_esc > 0) {
                skip_esc--;
                continue;
            }
            if (c == 27) { // ESC
                skip_esc = 2; // следующие 2 символа — часть последовательности
                continue;
            }

            // Выход
            if (c == 4) { // Ctrl+D
                eof = 1;
                break;
            }

            // Enter
            if (c == '\n' || c == '\r') {
                break;
            }

            // Backspace (стирание)
            if (c == 127 || c == 8) {
                if (linelen > 0) {
                    linelen--;
                    if (interactive) {
                        printf("\b \b");
                        fflush(stdout);
                    }
                }
                continue;
            }

            // Только печатные символы
            if (isprint((unsigned char)c)) {
                if (linelen < LINE_CAPACITY - 1) {
                    line[linelen++] = c;
                    if (interactive) {
                        putchar(c);
                        fflush(stdout);
                    }
                }
            }
            // Всё остальное игнорируется
        }

        if (interactive) printf("\n");

        if (eof && linelen == 0) {
            printf("[P] (EOF).\n");
            break;
        }

        if (linelen == 0) {
            printf("[P] Пустая строка\n");
            break;
        }

        line[linelen] = '\0';

        // Отправка в канал
        if (write_all(pipefd[1], line, linelen) == -1 ||
            write_all(pipefd[1], "\n", 1) == -1) {
            perror("[P] write");
            rc = EXIT_FAILURE;
            break;
        }
    }

cleanup:
    if (interactive) restore_terminal();
    close(pipefd[1]);
    {
        int status = 0;
        while (waitpid(pid, &status, 0) == -1 && errno == EINTR)
            ;
        if (WIFEXITED(status) && WEXITSTATUS(status) != 0)
            rc = EXIT_FAILURE;
    }
    printf("[P] Потомок завершился.\n");
    return rc;
}