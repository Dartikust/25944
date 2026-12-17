#include "../task30/common.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <unistd.h>

#ifdef __sun
#include <sys/ioctl.h>
#include <sys/filio.h>
#endif

static int enable_sigio(int fd, int accepted)
{
#ifdef __sun
    int enabled = 1;
#else
    int flags;
    (void)accepted;
#endif

    if (set_nonblocking(fd) == -1)
    {
        return -1;
    }
    if (fcntl(fd, F_SETOWN, (int)getpid()) == -1) // Направляем SIGIO процессу сервера.
    {
        perror("fcntl F_SETOWN");
        return -1;
    }
#ifdef __sun
    if (ioctl(fd, FIOASYNC, &enabled) == -1)
    {
        if (accepted && errno == EPIPE)
        {
            return 0; // клиент уже закрыл соединение, дочитаем данные и EOF
        }
        perror("ioctl FIOASYNC");
        return -1;
    }
#else
    flags = fcntl(fd, F_GETFL);
    if (flags == -1 || fcntl(fd, F_SETFL, flags | O_ASYNC) == -1)
    {
        perror("fcntl O_ASYNC");
        return -1;
    }
#endif
    return 0;
}

static int serve(int listener, const sigset_t *signals)
{
    struct client clients[CLIENT_LIMIT];
    enum receive_result result;
    int i;
    int slot;
    int fd;
    int activity;
    int received;

    for (i = 0; i < CLIENT_LIMIT; i++)
    {
        clients[i].fd = -1;
    }

    for (;;)
    {
        activity = 0;
        slot = -1;
        for (i = 0; i < CLIENT_LIMIT; i++)
        {
            if (clients[i].fd == -1)
            {
                slot = i;
            }
        }
        if (slot != -1)
        {
            fd = accept(listener, NULL, NULL);
            if (fd >= 0)
            {
                if (enable_sigio(fd, 1) == -1)
                {
                    close(fd);
                    return 1;
                }
                clients[slot] = (struct client){.fd = fd};
                activity = 1;
            }
            else if (errno == EINTR || errno == ECONNABORTED)
            {
                activity = 1; // в очереди может быть следующее соединение
            }
            else if (errno != EAGAIN && errno != EWOULDBLOCK)
            {
                perror("accept");
                return 1;
            }
        }

        for (i = 0; i < CLIENT_LIMIT; i++)
        {
            if (clients[i].fd == -1)
            {
                continue;
            }
            result = receive_text(&clients[i]);
            if (result == OUTPUT_ERROR)
            {
                return 1;
            }
            if (result == DISCONNECTED || result == RECEIVE_ERROR)
            {
                close(clients[i].fd);
                clients[i].fd = -1;
            }
            if (result != WOULD_BLOCK)
            {
                activity = 1;
            }
        }

        if (!activity) // один SIGIO может соответствовать нескольким готовым сокетам
        {
            do
            {
                received = sigwaitinfo(signals, NULL); // забираем и сигнал, пришедший до ожидания
            }
            while (received == -1 && errno == EINTR);
            if (received == -1)
            {
                perror("sigwaitinfo");
                return 1;
            }
        }
    }
}

int main(int argc, char *argv[])
{
    struct sockaddr_un address;
    sigset_t signals;
    int status = parse_address(argc, argv, &address);
    int listener;

    if (status <= 0)
    {
        return status != 0;
    }
    if (select_locale() == -1)
    {
        return 1;
    }
    sigemptyset(&signals);
    sigaddset(&signals, SIGIO);
    if (sigprocmask(SIG_BLOCK, &signals, NULL) == -1) // SIGIO приходит в sigwaitinfo
    {
        perror("sigprocmask");
        return 1;
    }

    listener = open_server(&address);
    if (listener == -1)
    {
        return 1;
    }
    status = enable_sigio(listener, 0) == -1 ? 1 : serve(listener, &signals);
    return close_server(listener) || status;
}
