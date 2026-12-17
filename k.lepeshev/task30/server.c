#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <ctype.h>
#include <errno.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "task30.sock"

int writeAll(int fd, const char *text, size_t length){
    ssize_t n = 0;
    while(length > 0){
        n = write(fd, text, length);

        if(n == -1){
            if(errno == EINTR)
                continue;

            return -1;
        }

        if(n == 0){
            errno = EIO;
            return -1;
        }

        text += n;
        length -= (size_t)n;
    }

    return 0;
}

int main(void){
    int server_fd = socket(AF_UNIX, SOCK_STREAM, 0);

    if(server_fd == -1){
        perror("socket");
        exit(1);
    }

    struct sockaddr_un addr;

    memset(&addr, 0, sizeof(addr));

    addr.sun_family = AF_UNIX;

    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);

    if(bind(server_fd, (struct sockaddr*)&addr, sizeof(addr)) == -1){
        perror("bind");
        close(server_fd);
        exit(1);
    }

    if(listen(server_fd, 1) == -1){
        perror("listen");
        close(server_fd);
        unlink(SOCKET_PATH);
        exit(1);
    }

    int client_fd = accept(server_fd, NULL, NULL);

    if(client_fd == -1){
        perror("accept");
        close(server_fd);
        unlink(SOCKET_PATH);
        exit(1);
    }

    close(server_fd);

    char buffer[256];
    ssize_t n = 0;
    int result = 0;

    while(1){
        n = read(client_fd, buffer, sizeof(buffer));

        if(n == -1){
            if(errno == EINTR)
                continue;

            perror("read");
            result = 1;
            break;
        }

        if(n == 0)
            break;

        for(ssize_t i=0; i < n; i++)
            buffer[i] = (char)toupper((unsigned char)buffer[i]);

        if(writeAll(STDOUT_FILENO, buffer, (size_t)n) == -1){
            perror("write stdout");
            result = 1;
            break;
        }
    }

    close(client_fd);

    if(unlink(SOCKET_PATH) == -1){
        perror("unlink");
        result = 1;
    }

    exit(result);
}