#ifdef __sun
#define __EXTENSIONS__
#else
#define _GNU_SOURCE
#endif

#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/un.h>
#include <termios.h>
#include <unistd.h>

#include "socket_io.h"

#define INPUT_BUF_SIZE 1024
#define FG_IDLE_DEMO_MS 4000

typedef struct {
    char data[INPUT_BUF_SIZE];
    size_t len;
} SingleByteBuffer;

static struct termios orig_termios;
static bool termios_saved = false;
static bool raw_active = false;

static bool is_foreground(void) {
    if (!isatty(STDIN_FILENO)) {
        return true;
    }
    pid_t fg_pgrp = tcgetpgrp(STDIN_FILENO);
    return (fg_pgrp != -1 && fg_pgrp == getpgrp());
}

static void restore_terminal(void) {
    if (termios_saved && raw_active) {
        tcsetattr(STDIN_FILENO, TCSANOW, &orig_termios);
        raw_active = false;
    }
}

static void handle_exit_signal(int sig) {
    (void)sig;
    restore_terminal();
    _exit(0);
}

static void handle_sigtstp(int sig);

static void handle_sigcont(int sig) {
    (void)sig;

    struct sigaction sa_tstp;
    memset(&sa_tstp, 0, sizeof(sa_tstp));
    sa_tstp.sa_handler = handle_sigtstp;
    sigaction(SIGTSTP, &sa_tstp, NULL);
}

static void handle_sigtstp(int sig) {
    (void)sig;
    restore_terminal();

    struct sigaction sa_dfl;
    memset(&sa_dfl, 0, sizeof(sa_dfl));
    sa_dfl.sa_handler = SIG_DFL;
    sigaction(SIGTSTP, &sa_dfl, NULL);

    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGTSTP);
    sigprocmask(SIG_UNBLOCK, &set, NULL);

    raise(SIGTSTP);
}

static void init_signals(void) {
    signal(SIGPIPE, SIG_IGN);
    signal(SIGTTOU, SIG_IGN);
    signal(SIGTTIN, SIG_IGN);

    struct sigaction sa_exit;
    memset(&sa_exit, 0, sizeof(sa_exit));
    sa_exit.sa_handler = handle_exit_signal;
    sigaction(SIGINT, &sa_exit, NULL);
    sigaction(SIGTERM, &sa_exit, NULL);

    struct sigaction sa_tstp;
    memset(&sa_tstp, 0, sizeof(sa_tstp));
    sa_tstp.sa_handler = handle_sigtstp;
    sigaction(SIGTSTP, &sa_tstp, NULL);

    struct sigaction sa_cont;
    memset(&sa_cont, 0, sizeof(sa_cont));
    sa_cont.sa_handler = handle_sigcont;
    sigaction(SIGCONT, &sa_cont, NULL);

    atexit(restore_terminal);
}

static void sync_terminal_mode(void) {
    if (!isatty(STDIN_FILENO)) {
        return;
    }

    if (is_foreground()) {
        if (!termios_saved) {
            if (tcgetattr(STDIN_FILENO, &orig_termios) == -1) {
                return;
            }
            termios_saved = true;
        }
        if (!raw_active) {
            struct termios raw = orig_termios;
            raw.c_lflag &= ~(ICANON | ECHO);
            raw.c_cc[VMIN] = 1;
            raw.c_cc[VTIME] = 0;
            if (tcsetattr(STDIN_FILENO, TCSANOW, &raw) == 0) {
                raw_active = true;
            }
        }
    } else {
        restore_terminal();
    }
}

static void discard_escape_sequence(void) {
    if (!raw_active) {
        return;
    }

    struct termios tmp;
    if (tcgetattr(STDIN_FILENO, &tmp) == -1) {
        return;
    }

    struct termios nonblock_t = tmp;
    nonblock_t.c_cc[VMIN] = 0;
    nonblock_t.c_cc[VTIME] = 1;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &nonblock_t) == -1) {
        return;
    }

    unsigned char seq;
    while (read(STDIN_FILENO, &seq, 1) == 1) {
        if ((seq >= 'A' && seq <= 'Z') || (seq >= 'a' && seq <= 'z') || seq == '~') {
            break;
        }
    }

    tcsetattr(STDIN_FILENO, TCSANOW, &tmp);
}

static bool buf_append_single_byte(SingleByteBuffer *buf, unsigned char ch) {
    if (buf->len >= INPUT_BUF_SIZE - 1) {
        return false;
    }
    bool is_printable_ascii = (ch >= 0x20 && ch <= 0x7E);
    bool is_newline = (ch == '\n');

    if (!is_printable_ascii && !is_newline) {
        return false;
    }

    buf->data[buf->len++] = (char)ch;
    buf->data[buf->len] = '\0';
    return true;
}

static void fill_demo_message(SingleByteBuffer *buf, int counter) {
    char raw_msg[128];
    snprintf(raw_msg, sizeof(raw_msg), "[client32 demo pid=%ld] auto message #%d\n",
             (long)getpid(), counter);

    buf->len = 0;
    buf->data[0] = '\0';
    for (size_t i = 0; raw_msg[i] != '\0'; i++) {
        buf_append_single_byte(buf, (unsigned char)raw_msg[i]);
    }
}

static ssize_t read_or_demo_line(int socket_fd, SingleByteBuffer *buf, int *demo_counter) {
    buf->len = 0;
    buf->data[0] = '\0';
    bool is_tty = isatty(STDIN_FILENO);

    while (1) {
        sync_terminal_mode();

        bool foreground = is_foreground();
        struct pollfd watched[] = {
            {foreground ? STDIN_FILENO : -1, POLLIN, 0},
            {socket_fd, POLLIN, 0}
        };

        int timeout = (buf->len == 0 && is_tty) ? FG_IDLE_DEMO_MS : -1;
        int ready = poll(watched, 2, foreground ? timeout : 200);

        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }

        if (watched[1].revents & (POLLHUP | POLLERR | POLLNVAL)) {
            return 0;
        }
        if (watched[1].revents & POLLIN) {
            char ignored;
            ssize_t count = read(socket_fd, &ignored, 1);
            if (count == 0) {
                return 0;
            }
            if (count < 0 && errno != EINTR) {
                return -1;
            }
        }
        if (!foreground) {
            continue;
        }
        if (ready == 0 && buf->len == 0 && is_tty) {
            (*demo_counter)++;
            fill_demo_message(buf, *demo_counter);
            return (ssize_t)buf->len;
        }
        if (watched[0].revents == 0) {
            continue;
        }

        unsigned char ch = 0;
        ssize_t n = read(STDIN_FILENO, &ch, 1);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (n == 0) {
            return (ssize_t)buf->len;
        }

        if (is_tty && ch == 0x04) {
            if (buf->len == 0) {
                return 0;
            }
            continue;
        }

        if (ch == 0x1B) {
            discard_escape_sequence();
            continue;
        }

        if (is_tty && (ch == 0x7F || ch == 0x08)) {
            if (buf->len > 0) {
                buf->len--;
                buf->data[buf->len] = '\0';
                if (write(STDOUT_FILENO, "\b \b", 3) < 0) {
                    /* ignore */
                }
            }
            continue;
        }

        if (ch == '\r' || ch == '\n') {
            buf_append_single_byte(buf, '\n');
            if (is_tty) {
                if (write(STDOUT_FILENO, "\n", 1) < 0) {
                    /* ignore */
                }
            }
            return (ssize_t)buf->len;
        }

        if (buf_append_single_byte(buf, ch)) {
            if (is_tty) {
                if (write(STDOUT_FILENO, &ch, 1) < 0) {
                    /* ignore */
                }
            }
        }
        if (buf->len == INPUT_BUF_SIZE - 1) {
            return (ssize_t)buf->len;
        }
    }
}

int main(void) {
    init_signals();

    int sock_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sock_fd == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    struct sockaddr_un addr;
    init_socket_address(&addr);

    bool connected = false;
    for (int attempt = 0; attempt < 20; attempt++) {
        if (connect(sock_fd, (struct sockaddr *)&addr, sizeof(addr)) == 0) {
            connected = true;
            break;
        }
        if (errno != ENOENT && errno != ECONNREFUSED) {
            break;
        }
        (void)poll(NULL, 0, 50);
    }

    if (!connected) {
        perror("connect");
        close(sock_fd);
        return EXIT_FAILURE;
    }

    SingleByteBuffer buf;
    int demo_counter = 0;
    int status = EXIT_SUCCESS;
    while (1) {
        ssize_t len = read_or_demo_line(sock_fd, &buf, &demo_counter);
        if (len < 0) {
            perror("poll or read input");
            status = EXIT_FAILURE;
            break;
        }
        if (len == 0) {
            break;
        }
        if (write_all(sock_fd, buf.data, (size_t)len) == -1) {
            perror("write socket");
            status = EXIT_FAILURE;
            break;
        }
    }

    restore_terminal();
    close(sock_fd);
    return status;
}
