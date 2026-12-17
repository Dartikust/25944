#define _POSIX_C_SOURCE 200112L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <termios.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "task31.sock"

static struct termios original;
static volatile sig_atomic_t terminal_changed = 0;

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

static int setup_terminal(void)
{
    struct termios mode;
    struct sigaction action;
    sigset_t blocked, old_mask;

    if (tcgetattr(STDIN_FILENO, &original) == -1)
        return -1;

    sigemptyset(&blocked);
    sigaddset(&blocked, SIGINT);
    sigaddset(&blocked, SIGTERM);
    sigaddset(&blocked, SIGHUP);
    sigaddset(&blocked, SIGQUIT);
    sigaddset(&blocked, SIGPIPE);

    if (sigprocmask(SIG_BLOCK, &blocked, &old_mask) == -1)
        return -1;

    memset(&action, 0, sizeof(action));
    action.sa_mask = blocked;
    action.sa_handler = stop_client;

    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1 ||
        sigaction(SIGHUP, &action, NULL) == -1 ||
        sigaction(SIGQUIT, &action, NULL) == -1) {
        sigprocmask(SIG_SETMASK, &old_mask, NULL);
        return -1;
    }

    mode = original;
    mode.c_lflag &= ~(ICANON | ECHO | ECHONL | ISIG | IEXTEN);
    mode.c_iflag &= ~(IXON | ICRNL | INLCR | IGNCR);
    mode.c_cc[VMIN] = 1;
    mode.c_cc[VTIME] = 0;

    if (tcsetattr(STDIN_FILENO, TCSANOW, &mode) == -1) {
        sigprocmask(SIG_SETMASK, &old_mask, NULL);
        return -1;
    }

    terminal_changed = 1;
    if (sigprocmask(SIG_SETMASK, &old_mask, NULL) == -1) {
        restore_terminal();
        return -1;
    }

    return 0;
}

/* Read the next escape byte, with a timeout for a lone Escape key. */
static int escape_byte(int interactive)
{
    struct termios current, timed;
    int ch;

    if (!interactive)
        return getchar();

    if (tcgetattr(STDIN_FILENO, &current) == -1)
        return EOF;

    timed = current;
    timed.c_cc[VMIN] = 0;
    timed.c_cc[VTIME] = 2;

    if (tcsetattr(STDIN_FILENO, TCSANOW, &timed) == -1)
        return EOF;

    ch = getchar();
    tcsetattr(STDIN_FILENO, TCSANOW, &current);

    /* A timeout is reported by getchar as EOF, but input will continue. */
    if (ch == EOF && feof(stdin))
        clearerr(stdin);

    return ch;
}

/* Ignore CSI and SS3 sequences from arrows, function keys and NumPad. */
static void skip_escape(int interactive)
{
    int ch = escape_byte(interactive);

    if (ch == '[' || ch == 'O') {
        ch = escape_byte(interactive);

        if (ch == '[')
            ch = escape_byte(interactive);

        while (ch != EOF && ch >= 0x20 && ch <= 0x3f)
            ch = escape_byte(interactive);
    }

    if (ch == '\n' || ch == '\r' || ch == 3 || ch == 4)
        ungetc(ch, stdin);
}

static int send_all(int fd, const char *text, size_t length)
{
    ssize_t n;

    while (length > 0) {
        n = write(fd, text, length);

        if (n == -1 && errno == EINTR)
            continue;

        if (n <= 0) {
            if (n == 0)
                errno = EIO;
            return -1;
        }

        text += n;
        length -= (size_t)n;
    }

    return 0;
}

static int send_text(int fd, const char *label)
{
    int interactive = isatty(STDIN_FILENO);
    size_t capacity = 256, length = 0;
    size_t prefix = label != NULL ? strlen(label) : 0;
    char *text = malloc(capacity);
    char *larger;
    int ch, result = EXIT_SUCCESS;

    if (text == NULL) {
        perror("malloc");
        return EXIT_FAILURE;
    }

    if (prefix > 0)
        memcpy(text, label, prefix);

    if (interactive && setup_terminal() == -1) {
        perror("terminal setup");
        free(text);
        return EXIT_FAILURE;
    }

    setvbuf(stdin, NULL, _IONBF, 0);

    while ((ch = getchar()) != EOF) {
        if (interactive && ch == 3) {
            length = 0;
            result = EXIT_FAILURE;
            break;
        }

        if (interactive && ch == 4)
            break;

        if (ch == 27) {
            skip_escape(interactive);
            continue;
        }

        if (interactive && (ch == original.c_cc[VERASE] ||
                            ch == 127 || ch == 8)) {
            if (length > 0) {
                length--;
                fputs("\b \b", stdout);
                fflush(stdout);
            }
            continue;
        }

        if (ch == '\r' || ch == '\n')
            ch = '\n';
        else if (!isprint(ch))
            continue;

        if (length + prefix == capacity) {
            if (capacity > (size_t)-1 / 2) {
                fprintf(stderr, "Input too long\n");
                result = EXIT_FAILURE;
                break;
            }

            capacity *= 2;
            larger = realloc(text, capacity);
            if (larger == NULL) {
                perror("realloc");
                result = EXIT_FAILURE;
                break;
            }
            text = larger;
        }

        text[prefix + length++] = (char)ch;

        if (interactive) {
            putchar(ch);
            fflush(stdout);
        }

        /* Enter sends the line, but keeps the connection open. */
        if (ch == '\n') {
            if (send_all(fd, text, prefix + length) == -1) {
                perror("write");
                result = EXIT_FAILURE;
                break;
            }
            length = 0;
        }
    }

    if (ferror(stdin)) {
        perror("stdin");
        result = EXIT_FAILURE;
    }

    if (result == EXIT_SUCCESS && length > 0) {
        if (send_all(fd, text, prefix + length) == -1) {
            perror("write");
            result = EXIT_FAILURE;
        }
    }

    restore_terminal();
    free(text);
    return result;
}

int main(int argc, char *argv[])
{
    int fd, result;
    const char *label = NULL;
    const char *ready_path;
    FILE *ready_file;
    struct sockaddr_un address;

    if (argc == 2 && strcmp(argv[1], "X") == 0)
        label = "X: ";
    else if (argc == 2 && strcmp(argv[1], "Y") == 0)
        label = "Y: ";
    else if (argc != 1) {
        fprintf(stderr, "Usage: %s [X|Y]\\n", argv[0]);
        return EXIT_FAILURE;
    }

    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, SOCKET_PATH);

    if (connect(fd, (struct sockaddr *)&address, sizeof(address)) == -1) {
        perror("connect");
        close(fd);
        return EXIT_FAILURE;
    }

    signal(SIGPIPE, SIG_IGN);

    /* Optional readiness notification used only by demo.sh. */
    ready_path = getenv("LAB_READY_FILE");
    if (ready_path != NULL) {
        ready_file = fopen(ready_path, "w");
        if (ready_file == NULL || fclose(ready_file) == EOF) {
            perror("ready file");
            close(fd);
            return EXIT_FAILURE;
        }
    }

    result = send_text(fd, label);
    close(fd);

    return result;
}