#include "common.h"

#include <errno.h>
#include <stdio.h>
#include <unistd.h>

static int send_text(int fd)
{
    char buffer[BUFFER_SIZE];
    ssize_t length;

    for (;;)
    {
        length = read(STDIN_FILENO, buffer, sizeof(buffer)); // клавиатура или перенаправленный stdin
        if (length == 0)
        {
            return 0;
        }
        if (length == -1 && errno == EINTR)
        {
            continue;
        }
        if (length == -1)
        {
            perror("stdin");
            return 1;
        }
        if (write_all(fd, buffer, (size_t)length) == -1)
        {
            perror("send text");
            return 1;
        }
    }
}

int main(int argc, char *argv[])
{
    struct sockaddr_un address;
    int fd;
    int status = parse_address(argc, argv, &address);

    if (status <= 0)
    {
        return status != 0;
    }
    fd = open_socket();
    if (fd == -1)
    {
        return 1;
    }
    if (connect(fd, (struct sockaddr *)&address, sizeof(address)) == -1) // Подключаемся по пути, заданному серверу.
    {
        perror("connect");
        close(fd);
        return 1;
    }

    status = send_text(fd);
    if (close(fd) == -1) // закрытие соединения сообщает серверу конец текста
    {
        perror("close");
        status = 1;
    }
    return status;
}
