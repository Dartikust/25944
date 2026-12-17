#define _POSIX_C_SOURCE 200112L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <termios.h>
#include <poll.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "task30.sock"

static struct termios original;
static volatile sig_atomic_t terminal_changed = 0;

/* Восстановление настроек терминала. */
static void restore_terminal(void)
{
    if (terminal_changed) {
        tcsetattr(STDIN_FILENO, TCSANOW, &original);
        terminal_changed = 0;
    }
}

static void stop_client(int signo)
{
    restore_terminal();
    _exit(128 + signo);
}

/* Ожидание следующего байта управляющей последовательности. */
static int escape_byte(int interactive)
{
    struct pollfd input;

    if (interactive) {
        input.fd = STDIN_FILENO;
        input.events = POLLIN;

        if (poll(&input, 1, 150) <= 0)
            return EOF;
    }

    return getchar();
}

/* Игнорирование управляющих последовательностей клавиатуры. */
static void skip_escape(int interactive)
{
    int ch = escape_byte(interactive);

    if (ch == '[' || ch == 'O') {
        ch = escape_byte(interactive);

        if (ch == '[')
            ch = escape_byte(interactive);

        while (ch != EOF && ch >= 0x20 && ch <= 0x3f)
            ch = escape_byte(interactive);

        if (ch == '\n' || ch == '\r' || ch == 4)
            ungetc(ch, stdin);

    } else if (ch != EOF &&
               (ch == '\n' || ch == '\r' || ch == 4)) {
        ungetc(ch, stdin);
    }
}

/* Чтение строки с фильтрацией символов. */
static int read_text(char **text, size_t *length)
{
    int interactive = isatty(STDIN_FILENO);
    struct termios mode;
    struct sigaction action;
    sigset_t blocked, old_mask;
    size_t capacity = 256;
    unsigned char erase_key = 127;
    int ch;
    char *larger;

    *length = 0;
    *text = malloc(capacity);

    if (*text == NULL) {
        perror("malloc");
        return -1;
    }

    if (interactive) {
        if (tcgetattr(STDIN_FILENO, &original) == -1) {
            perror("tcgetattr");
            return -1;
        }

        sigemptyset(&blocked);
        sigaddset(&blocked, SIGINT);
        sigaddset(&blocked, SIGTERM);
        sigaddset(&blocked, SIGHUP);
        sigaddset(&blocked, SIGQUIT);

        if (sigprocmask(SIG_BLOCK, &blocked, &old_mask) == -1) {
            perror("sigprocmask");
            return -1;
        }

        memset(&action, 0, sizeof(action));
        action.sa_handler = stop_client;
        action.sa_mask = blocked;

        if (sigaction(SIGINT, &action, NULL) == -1 ||
            sigaction(SIGTERM, &action, NULL) == -1 ||
            sigaction(SIGHUP, &action, NULL) == -1 ||
            sigaction(SIGQUIT, &action, NULL) == -1) {
            perror("sigaction");
            return -1;
        }

        erase_key = original.c_cc[VERASE];
        mode = original;

        mode.c_lflag &= ~(ICANON | ECHO | ECHONL | IEXTEN | ISIG);
        mode.c_iflag &= ~IXON;

        mode.c_cc[VMIN] = 1;
        mode.c_cc[VTIME] = 0;

        if (tcsetattr(STDIN_FILENO, TCSANOW, &mode) == -1) {
            perror("tcsetattr");
            return -1;
        }

        terminal_changed = 1;

        if (sigprocmask(SIG_SETMASK, &old_mask, NULL) == -1) {
            perror("sigprocmask");
            restore_terminal();
            return -1;
        }
    }

    setvbuf(stdin, NULL, _IONBF, 0);

    while ((ch = getchar()) != EOF) {

        /* Ctrl+C */
        if (interactive && ch == 3) {
            restore_terminal();
            return -1;
        }

        /* Стрелки и другие ESC-последовательности. */
        if (ch == 27) {
            skip_escape(interactive);
            continue;
        }

        if (ch == '\r' || ch == '\n') {
            ch = '\n';

        } else if (interactive && ch == 4) {
            if (*length > 0)
                ch = '\n';
            else
                break;

        } else if (interactive &&
                   (ch == erase_key || ch == 127 || ch == 8)) {

            if (*length > 0) {
                --*length;
                fputs("\b \b", stdout);
                fflush(stdout);
            }

            continue;

        } else if (!isprint(ch)) {
            continue;
        }

        /* Увеличиваем буфер при необходимости. */
        if (*length == capacity) {
            if (capacity > (size_t)-1 / 2) {
                fprintf(stderr, "Input too long\n");
                restore_terminal();
                return -1;
            }

            capacity *= 2;
            larger = realloc(*text, capacity);

            if (larger == NULL) {
                perror("realloc");
                restore_terminal();
                return -1;
            }

            *text = larger;
        }

        (*text)[(*length)++] = (char)ch;

        if (interactive) {
            putchar(ch);
            fflush(stdout);
        }

        if (ch == '\n')
            break;
    }

    restore_terminal();

    if (ferror(stdin)) {
        perror("stdin");
        return -1;
    }

    return 0;
}

int main(void)
{
    int client_fd;
    struct sockaddr_un address;
    char *text = NULL;
    size_t length, sent = 0;
    ssize_t n;

    client_fd = socket(AF_UNIX, SOCK_STREAM, 0);

    if (client_fd == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, SOCKET_PATH);

    if (connect(client_fd, (struct sockaddr *)&address,
                sizeof(address)) == -1) {
        perror("connect");
        close(client_fd);
        return EXIT_FAILURE;
    }

    signal(SIGPIPE, SIG_IGN);

    if (read_text(&text, &length) == -1) {
        free(text);
        close(client_fd);
        return EXIT_FAILURE;
    }

    while (sent < length) {
        n = write(client_fd, text + sent, length - sent);

        if (n == -1 && errno == EINTR)
            continue;

        if (n <= 0) {
            if (n == 0)
                errno = EIO;

            perror("write");
            free(text);
            close(client_fd);
            return EXIT_FAILURE;
        }

        sent += (size_t)n;
    }

    free(text);
    close(client_fd);

    return EXIT_SUCCESS;
}