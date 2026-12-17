#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <ctype.h>
#include <errno.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <aio.h>
#include <signal.h>
#include <time.h>

#define SOCKET_PATH "task32.sock"
#define GO_BYTE 'G'
#define READ_SIZE 128
#define SEND_BYTES 1200
#define LINE_SIZE 40

#define MAX_CLIENTS 2
#define RUN_TIMEOUT 20

volatile sig_atomic_t stop = 0;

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

void handleSignal(int sig){
    (void)sig;
    stop = 1;
}

void cancelPending(struct aiocb *requests, const struct aiocb **pending){
    for(int i=0; i < MAX_CLIENTS; i++){
        if(pending[i] == NULL)
            continue;

        shutdown(requests[i].aio_fildes, SHUT_RDWR);

        if(aio_cancel(requests[i].aio_fildes, &requests[i]) == -1)
            perror("aio_cancel");
    }

    int error = 0;

    for(int i=0; i < MAX_CLIENTS; i++){
        if(pending[i] == NULL)
            continue;
        
        error = aio_error(&requests[i]);

        while(error == EINPROGRESS){
            if(aio_suspend(&pending[i], 1, NULL) == -1 && errno != EINTR && errno != EAGAIN){
                perror("aio_suspend cleanup");
                break;
            }

            error = aio_error(&requests[i]);
        }

        if(error != EINPROGRESS && error != -1){
            aio_return(&requests[i]);
            pending[i] = NULL;
        }
    }
}

int serveClients(int server_fd, int *clients){
    for(int i=0; i < MAX_CLIENTS; i++){
        while(!stop){
            clients[i] = accept(server_fd, NULL, NULL);

            if(clients[i] == -1 && errno == EINTR)
                continue;

            break;
        }

        if(stop)
            return 1;

        if(clients[i] == -1){
            perror("accept");
            return 1;
        }

        printf("Client %d connected\n", i + 1);
    }
    fflush(stdout);

    static struct aiocb requests[MAX_CLIENTS];
    static char buffers[MAX_CLIENTS][READ_SIZE];
    const struct aiocb *pending[MAX_CLIENTS];

    for(int i=0; i < MAX_CLIENTS; i++)
        pending[i] = NULL;

    for(int i=0; i < MAX_CLIENTS; i++){
        requests[i].aio_fildes = clients[i];
        requests[i].aio_buf = buffers[i];
        requests[i].aio_nbytes = sizeof(buffers[i]);
        requests[i].aio_offset = 0;
        requests[i].aio_reqprio = 0;
        requests[i].aio_sigevent.sigev_notify = SIGEV_NONE;
    }

    struct timespec begin, end;
    struct timespec timeout = {1, 0};
    char go = GO_BYTE;

    if(stop)
        return 1;


    if(clock_gettime(CLOCK_MONOTONIC, &begin) == -1){
        perror("clock_gettime");
        return 1;
    }

    for(int i=0; i < MAX_CLIENTS; i++){
        if(writeAll(clients[i], &go, 1) == -1){
            perror("write GO");
            return 1;
        }
    }

    int result = 0;
    char output[SEND_BYTES * MAX_CLIENTS];
    size_t shown = 0;
    int remaining = MAX_CLIENTS;
    size_t received[MAX_CLIENTS] = {0};

    for(int i=0; i < MAX_CLIENTS; i++){
        if(aio_read(&requests[i]) == -1){
            perror("aio_read");
            result = 1;
            break;
        }

        pending[i] = &requests[i];
    }

    int error = 0;
    ssize_t n = 0;

    while(!stop && result == 0 && remaining > 0){
        if(aio_suspend(pending, MAX_CLIENTS, &timeout) == -1){
            if(errno != EINTR && errno != EAGAIN){
                perror("aio_suspend");
                result = 1;
                break;
            }
        }

        for(int i=0; i < MAX_CLIENTS && !stop; i++){
            if(pending[i] == NULL)
                continue;

            error = aio_error(&requests[i]);

            if(error == EINPROGRESS)
                continue;

            if(error == -1){
                perror("aio_error");
                result = 1;
                break;
            }

            n = aio_return(&requests[i]);
            pending[i] = NULL;

            if(error != 0 || n == -1){
                if(error != 0)
                    errno = error;

                perror("aio read result");
                result = 1;
                break;
            }

            if(n == 0){
                close(clients[i]);
                clients[i] = -1;
                remaining--;
                continue;
            }

            if((size_t)n > SEND_BYTES - received[i]){
                fprintf(stderr, "Client %d sent too much data\n", i + 1);
                result = 1;
                break;
            }

            for(ssize_t j=0; j < n; j++){
                output[shown] = (char)toupper((unsigned char)buffers[i][j]);
                shown++;
            }

            received[i] += (size_t)n;

            if(aio_read(&requests[i]) == -1){
                perror("aio_read");
                result = 1;
                break;
            }

            pending[i] = &requests[i];
        }
    }

    if(stop || result != 0){
        cancelPending(requests, pending);
        return 1;
    }

    if(clock_gettime(CLOCK_MONOTONIC, &end) == -1){
        perror("clock_gettime");
        return 1;
    }

    if(received[0] != SEND_BYTES || received[1] != SEND_BYTES){
        fprintf(stderr, "Incorrect amount of received data\n");
        return 1;
    }

    for(size_t i=0; i < shown; i++){
        putchar(output[i]);

        if((i + 1) % LINE_SIZE == 0)
            putchar('\n');
    }

    for(int i=0; i < MAX_CLIENTS; i++)
        printf("Client %d disconnected\n", i + 1);

    double milliseconds = (double)(end.tv_sec - begin.tv_sec) * 1000.0 + (end.tv_nsec - begin.tv_nsec) / 1000000.0;

    printf("Time: %.3f ms\n", milliseconds);

    if(fflush(stdout) == EOF){
        perror("fflush");
        return 1;
    }

    return 0;
}

int main(void){
    struct sigaction sa;

    memset(&sa, 0, sizeof(sa));

    sigemptyset(&sa.sa_mask);
    
    sa.sa_handler = handleSignal;

    sa.sa_flags = 0;

    if(sigaction(SIGINT, &sa, NULL) == -1){
        perror("sigaction SIGINT");
        exit(1);
    }

    if(sigaction(SIGTERM, &sa, NULL) == -1){
        perror("sigaction SIGTERM");
        exit(1);
    }

    if(sigaction(SIGALRM, &sa, NULL) == -1){
        perror("sigaction SIGALRM");
        exit(1);
    }

    if(signal(SIGPIPE, SIG_IGN) == SIG_ERR){
        perror("signal SIGPIPE");
        exit(1);
    }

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

    int clients[MAX_CLIENTS];

    for(int i=0; i < MAX_CLIENTS; i++)
        clients[i] = -1;
        
    int result = 1;

    if(listen(server_fd, MAX_CLIENTS) == -1)
        perror("listen");
    else{
        alarm(RUN_TIMEOUT);
        result = serveClients(server_fd, clients);
        alarm(0);
    }

    if(stop)
        fprintf(stderr, "Run interrupted or timed out\n");

    for(int i=0; i < MAX_CLIENTS; i++){
        if(clients[i] != -1)
            close(clients[i]);
    }

    close(server_fd);
    if(unlink(SOCKET_PATH) == -1){
        perror("unlink");
        result = 1;
    }

    exit(result);
}
