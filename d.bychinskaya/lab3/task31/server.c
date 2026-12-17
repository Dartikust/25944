#include "../task30/common.h"

#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <unistd.h>

static int serve(int listener)
{
    struct pollfd sockets[CLIENT_LIMIT + 1];
    struct client clients[CLIENT_LIMIT];
    enum receive_result result;
    int slot;
    int i;
    int fd;

    sockets[0].events = POLLIN; // нулевой элемент отведён слушающему сокету
    for (i = 1; i <= CLIENT_LIMIT; i++)
    {
        sockets[i].fd = -1; // poll пропускает свободные элементы
        sockets[i].events = POLLIN;
    }

    for (;;)
    {
        slot = 0;
        for (i = 1; i <= CLIENT_LIMIT; i++)
        {
            if (sockets[i].fd == -1)
            {
                slot = i;
                break;
            }
        }
        sockets[0].fd = slot == 0 ? -1 : listener; // при заполнении ждём свободное место
        if (poll(sockets, CLIENT_LIMIT + 1, -1) == -1) // Ждём готовности любого из сокетов без тайм-аута.
        {
            if (errno == EINTR)
            {
                continue;
            }
            perror("poll");
            return 1;
        }
        if (sockets[0].revents & POLLIN)
        {
            fd = accept(listener, NULL, NULL);
            if (fd >= 0)
            {
                if (set_nonblocking(fd) == -1)
                {
                    close(fd);
                    return 1;
                }
                clients[slot - 1] = (struct client){.fd = fd}; // У каждого клиента свой дескриптор и состояние декодирования.
                sockets[slot].fd = fd;
            }
            else if (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK &&
                     errno != ECONNABORTED)
            {
                perror("accept");
                return 1;
            }
        }
        else if (sockets[0].revents != 0)
        {
            fprintf(stderr, "Listening socket failed\n");
            return 1;
        }

        for (i = 1; i <= CLIENT_LIMIT; i++)
        {
            if (sockets[i].fd == -1 || sockets[i].revents == 0)
            {
                continue;
            }
            result = receive_text(&clients[i - 1]); // одна порция на клиента за проход
            if (result == OUTPUT_ERROR)
            {
                return 1;
            }
            if (result == DISCONNECTED || result == RECEIVE_ERROR)
            {
                close(sockets[i].fd);
                sockets[i].fd = -1;
            }
        }
    }
}

int main(int argc, char *argv[])
{
    struct sockaddr_un address;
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
    listener = open_server(&address);
    if (listener == -1)
    {
        return 1;
    }
    status = set_nonblocking(listener) == -1 ? 1 : serve(listener);
    return close_server(listener) || status;
}
