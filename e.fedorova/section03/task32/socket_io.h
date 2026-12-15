#ifndef SOCKET_IO_H
#define SOCKET_IO_H

#include <errno.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define SOCKET_PATH "./task32.sock"

static inline void init_socket_address(struct sockaddr_un *address)
{
    memset(address, 0, sizeof(*address));
    address->sun_family = AF_UNIX;
    memcpy(address->sun_path, SOCKET_PATH, sizeof(SOCKET_PATH));
}

static inline int write_all(int fd, const void *data, size_t length)
{
    const unsigned char *next = data;

    while (length > 0) {
        ssize_t written = write(fd, next, length);
        if (written < 0 && errno == EINTR) {
            continue;
        }
        if (written <= 0) {
            if (written == 0) {
                errno = EIO;
            }
            return -1;
        }
        next += written;
        length -= (size_t)written;
    }
    return 0;
}

#endif
