#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <errno.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <signal.h>

#define SOCKET_PATH "task32.sock"
#define GO_BYTE 'G'
#define BLOCK_SIZE 4
#define SEND_BYTES 1200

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

int main(int argc, char *argv[]){
    if(argc != 2){
        fprintf(stderr, "Usage: %s x|y\n", argv[0]);
        exit(1);
    }

    if((argv[1][0] != 'x' && argv[1][0] != 'y') || argv[1][1] != '\0'){
        fprintf(stderr, "Expected x or y\n");
        exit(1);
    }

    char symbol = argv[1][0];

    if(signal(SIGPIPE, SIG_IGN) == SIG_ERR){
        perror("signal SIGPIPE");
        exit(1);
    }

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);

    if(fd == -1){
        perror("socket");
        exit(1);
    }

    struct sockaddr_un addr;

    memset(&addr, 0, sizeof(addr));

    addr.sun_family = AF_UNIX;

    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);

    if(connect(fd, (struct sockaddr*)&addr, sizeof(addr)) == -1){
        perror("connect");
        close(fd);
        exit(1);
    }

    char go;
    ssize_t n = 0;

    while(1){
        n = read(fd, &go, 1);

        if(n == -1 && errno == EINTR)
            continue;

        break;
    }

    if(n != 1 || go != GO_BYTE){
        if(n == -1)
            perror("read GO");
        else
            fprintf(stderr, "Server did not send GO\n");

        close(fd);
        exit(1);
    }

    char buffer[BLOCK_SIZE];

    memset(buffer, symbol, sizeof(buffer));

    int result = 0;

    for(int i=0; i < SEND_BYTES / BLOCK_SIZE; i++){
        if(writeAll(fd, buffer, sizeof(buffer)) == -1){
            perror("write socket");
            result = 1;
            break;
        }
    }

    close(fd);
    exit(result);
}
