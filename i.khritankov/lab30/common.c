#include "common.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <locale.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <wctype.h>

static const char *socket_path; // путь сокета, созданного этим сервером

static void stop_server(int number)
{
    unlink(socket_path); // unlink и _exit можно вызвать из обработчика
    _exit(128 + number);
}

int parse_address(int argc, char *argv[], struct sockaddr_un *address)
{
    if (argc != 2 || argv[1][0] == '\0')
    {
        fprintf(stderr, "Usage: %s SOCKET_PATH\n", argv[0]);
        return -1;
    }
    if (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0)
    {
        printf("Usage: %s SOCKET_PATH\n", argv[0]);
        return 0;
    }
    if (strlen(argv[1]) >= sizeof(address->sun_path))
    {
        fprintf(stderr, "Socket path is too long\n");
        return -1;
    }

    memset(address, 0, sizeof(*address));
    address->sun_family = AF_UNIX;
    strcpy(address->sun_path, argv[1]); // длина проверена выше
    return 1;
}

int open_socket(void)
{
    int fd;

    if (signal(SIGPIPE, SIG_IGN) == SIG_ERR) // ошибка записи в закрытый канал придёт как EPIPE
    {
        perror("signal");
        return -1;
    }
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd == -1)
    {
        perror("socket");
    }
    return fd;
}

int open_server(const struct sockaddr_un *address)
{
    struct sigaction action;
    sigset_t signals;
    sigset_t previous;
    mode_t mask;
    int fd;
    int result;
    int saved_errno;

    fd = open_socket();
    if (fd == -1)
    {
        return -1;
    }

    sigemptyset(&signals);
    sigaddset(&signals, SIGINT);
    sigaddset(&signals, SIGTERM);
    if (sigprocmask(SIG_BLOCK, &signals, &previous) == -1)
    {
        perror("sigprocmask");
        close(fd);
        return -1;
    }

    mask = umask(077); // сокет доступен владельцу
    result = bind(fd, (const struct sockaddr *)address, sizeof(*address));
    saved_errno = errno;
    umask(mask);
    if (result == -1)
    {
        errno = saved_errno;
        perror("bind"); // существующий файл или сокет не удаляем
        close(fd);
        return -1;
    }

    socket_path = address->sun_path;
    action.sa_handler = stop_server;
    action.sa_flags = 0;
    action.sa_mask = signals;
    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1)
    {
        perror("sigaction");
        close_server(fd);
        return -1;
    }
    if (listen(fd, CLIENT_LIMIT) == -1)
    {
        perror("listen");
        close_server(fd);
        return -1;
    }
    if (sigprocmask(SIG_SETMASK, &previous, NULL) == -1)
    {
        perror("sigprocmask");
        close_server(fd);
        return -1;
    }
    return fd;
}

int close_server(int fd)
{
    int status = 0;

    if (unlink(socket_path) == -1 && errno != ENOENT)
    {
        perror("unlink");
        status = 1;
    }
    if (close(fd) == -1)
    {
        perror("close");
        status = 1;
    }
    return status;
}

int set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL);

    if (flags == -1 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1)
    {
        perror("fcntl O_NONBLOCK");
        return -1;
    }
    return 0;
}

int select_locale(void)
{
    if (setlocale(LC_CTYPE, "") == NULL &&
        setlocale(LC_CTYPE, "C.UTF-8") == NULL &&
        setlocale(LC_CTYPE, "en_US.UTF-8") == NULL)
    {
        fprintf(stderr, "Cannot select the character locale\n");
        return -1;
    }
    return 0;
}

int write_all(int fd, const char *buffer, size_t length)
{
    ssize_t written;

    while (length > 0) // write может записать только часть переданных байтов.
    {
        written = write(fd, buffer, length);
        if (written == -1 && errno == EINTR)
        {
            continue;
        }
        if (written <= 0)
        {
            if (written == 0)
            {
                errno = EIO;
            }
            return -1;
        }
        buffer += written;
        length -= (size_t)written;
    }
    return 0;
}

enum receive_result receive_text(struct client *client)
{
    char input[BUFFER_SIZE];
    char output[BUFFER_SIZE * MB_LEN_MAX];
    size_t offset = 0;
    size_t length = 0;
    size_t consumed;
    size_t produced;
    ssize_t received;
    wchar_t character;

    do
    {
        received = read(client->fd, input, sizeof(input));
    }
    while (received == -1 && errno == EINTR);

    if (received == -1)
    {
        if (errno == EAGAIN || errno == EWOULDBLOCK)
        {
            return WOULD_BLOCK;
        }
        perror("read");
        return RECEIVE_ERROR;
    }
    if (received == 0)
    {
        if (!mbsinit(&client->input))
        {
            fprintf(stderr, "Incomplete character at end of input\n");
            return RECEIVE_ERROR;
        }
        return DISCONNECTED;
    }

    while (offset < (size_t)received)
    {
        consumed = mbrtowc(&character, input + offset,
            (size_t)received - offset, &client->input);
        if (consumed == (size_t)-2)
        {
            break; // состояние сохранится до следующего чтения с этого сокета
        }
        if (consumed == (size_t)-1)
        {
            perror("mbrtowc");
            return RECEIVE_ERROR;
        }
        offset += consumed == 0 ? 1 : consumed;
        if (character <= 127)
        {
            character = (wchar_t)toupper((unsigned char)character);
        }
        else
        {
            character = (wchar_t)towupper((wint_t)character);
        }

        produced = wcrtomb(output + length, character, &client->output);
        if (produced == (size_t)-1)
        {
            perror("wcrtomb");
            return RECEIVE_ERROR;
        }
        length += produced;
    }
    if (write_all(STDOUT_FILENO, output, length) == -1)
    {
        perror("stdout");
        return OUTPUT_ERROR;
    }
    return RECEIVED;
}
