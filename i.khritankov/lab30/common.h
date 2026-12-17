#ifndef LAB_SOCKET_COMMON_H
#define LAB_SOCKET_COMMON_H

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <wchar.h>

#define BUFFER_SIZE 256
#define CLIENT_LIMIT 64

struct client
{
    int fd;
    mbstate_t input; // состояние декодирования отдельного клиента
    mbstate_t output;
};

enum receive_result
{
    RECEIVE_ERROR = -2,
    OUTPUT_ERROR = -1,
    DISCONNECTED = 0,
    RECEIVED = 1,
    WOULD_BLOCK = 2
};

int parse_address(int argc, char *argv[], struct sockaddr_un *address);
int open_socket(void);
int open_server(const struct sockaddr_un *address);
int close_server(int fd);
int set_nonblocking(int fd);
int select_locale(void);
int write_all(int fd, const char *buffer, size_t length);
enum receive_result receive_text(struct client *client);

#endif
