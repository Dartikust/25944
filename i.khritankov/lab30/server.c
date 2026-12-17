#include "common.h"

#include <errno.h>
#include <stdio.h>
#include <unistd.h>

int main(int argc, char *argv[])
{
    struct sockaddr_un address;
    struct client client = {0};
    enum receive_result result;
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

    do
    {
        client.fd = accept(listener, NULL, NULL); // ждём единственного клиента
    }
    while (client.fd == -1 && errno == EINTR);
    if (client.fd == -1)
    {
        perror("accept");
        close_server(listener);
        return 1;
    }

    do
    {
        result = receive_text(&client);
    }
    while (result == RECEIVED);
    close(client.fd);
    status = close_server(listener);
    return status || result != DISCONNECTED; // клиент закончил ввод, сервер тоже завершается
}
