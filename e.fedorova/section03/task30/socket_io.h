#ifndef SOCKET_IO_H
#define SOCKET_IO_H

#ifndef __EXTENSIONS__
#define __EXTENSIONS__ 1
#endif

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <errno.h>
#include <string.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define DEFAULT_SOCKET "./task30.sock"

static inline int makeAddress(struct sockaddr_un *address,
                              const char *path)
{
    size_t length = strlen(path);

    if (length == 0 || length >= sizeof(address->sun_path)) {
        errno = length == 0 ? EINVAL : ENAMETOOLONG;
        return -1;
    }

    memset(address, 0, sizeof(*address));
    address->sun_family = AF_UNIX;
    memcpy(address->sun_path, path, length + 1);

    return 0;
}

static inline int writeAll(int fd, const unsigned char *buffer,
                           size_t length)
{
    while (length > 0) {
        ssize_t count = write(fd, buffer, length);

        if (count < 0) {
            if (errno == EINTR)
                continue;

            return -1;
        }

        if (count == 0) {
            errno = EIO;
            return -1;
        }

        buffer += count;
        length -= (size_t)count;
    }

    return 0;
}

#endif
