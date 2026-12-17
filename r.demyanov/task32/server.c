#if defined(__sun)
#define __EXTENSIONS__ 1
#endif
#define _POSIX_C_SOURCE 200809L
#include <aio.h>
#include <ctype.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define SOCKET_PATH "./task32.sock"
enum { MAX_CLIENTS = 64, BUFFER_SIZE = 256, COMPLETION_SIGNAL = SIGUSR1 };

struct timing {
    bool running;
    struct timespec start;
};

static int start_timing(struct timing *timing)
{
    if (!timing->running) {
        if (clock_gettime(CLOCK_MONOTONIC, &timing->start) == -1) {
            perror("clock_gettime");
            return -1;
        }
        timing->running = true;
    }
    return 0;
}

static int finish_timing(struct timing *timing)
{
    if (fflush(stdout) == EOF) {
        perror("flush stdout");
        return -1;
    }
    struct timespec end;
    if (clock_gettime(CLOCK_MONOTONIC, &end) == -1) {
        perror("clock_gettime");
        return -1;
    }
    double ms = (end.tv_sec - timing->start.tv_sec) * 1000.0
              + (end.tv_nsec - timing->start.tv_nsec) / 1000000.0;
    fprintf(stderr, "AIO elapsed: %.3f ms\n", ms);
    timing->running = false;
    return 0;
}

struct client {
    int fd;
    FILE *text;
    char file_buffer[BUFFER_SIZE];
    unsigned char input[BUFFER_SIZE];
    struct aiocb request;
};

static void remove_socket_and_exit(int signo)
{
    unlink(SOCKET_PATH);
    _exit(128 + signo);
}

struct incoming {
    pthread_mutex_t lock;
    pthread_cond_t available;
    int fd;
    bool failed;
};

static struct incoming incoming = {
    .lock = PTHREAD_MUTEX_INITIALIZER,
    .available = PTHREAD_COND_INITIALIZER,
    .fd = -1
};

static void *accept_connections(void *argument)
{
    int listener = *(int *)argument;
    for (;;) {
        int fd = accept(listener, NULL, NULL);
        if (fd == -1 && (errno == EINTR || errno == ECONNABORTED)) {
            continue;
        }
        if (fd == -1) {
            perror("accept");
        }

        pthread_mutex_lock(&incoming.lock);
        if (fd != -1) {
            while (incoming.fd != -1) {
                pthread_cond_wait(&incoming.available, &incoming.lock);
            }
            incoming.fd = fd;
        } else {
            incoming.failed = true;
        }
        pthread_mutex_unlock(&incoming.lock);

        kill(getpid(), COMPLETION_SIGNAL);
        if (fd == -1) {
            return NULL;
        }
    }
}

static int queue_read(struct client *client)
{
    client->request = (struct aiocb){0};
    client->request.aio_fildes = client->fd;
    client->request.aio_buf = client->input;
    client->request.aio_nbytes = sizeof client->input;
    client->request.aio_sigevent.sigev_notify = SIGEV_SIGNAL;
    client->request.aio_sigevent.sigev_signo = COMPLETION_SIGNAL;
    if (aio_read(&client->request) == -1) {
        perror("aio_read");
        return -1;
    }
    return 0;
}

static int receive_chunk(struct client *client, struct timing *timing)
{
    int error = aio_error(&client->request);
    if (error == EINPROGRESS) {
        return 0;
    }
    if (error == -1) {
        perror("aio_error");
        return -1;
    }

    ssize_t count = aio_return(&client->request);
    if (error == EINTR) {
        return queue_read(client) == -1 ? -1 : 1;
    }
    if (error != 0) {
        errno = error;
        perror("aio_read completion");
    } else if (count < 0) {
        perror("aio_return");
    }

    if (count <= 0 || error != 0) {
        fprintf(stderr, "Client %d disconnected\n", client->fd);
        close(client->fd);
        client->fd = -1;
        if (client->text != NULL) {
            if (count < 0 || error != 0) {
                fclose(client->text);
                client->text = NULL;
            } else if (fseek(client->text, 0, SEEK_SET) != 0) {
                perror("rewind client text");
                return -1;
            }
        }
        if (error == ECONNRESET) {
            return 1;
        }
        return count == 0 && error == 0 ? 1 : -1;
    }

    if (start_timing(timing) == -1) {
        return -1;
    }
    for (ssize_t i = 0; i < count; ++i) {
        client->input[i] = (unsigned char)toupper(client->input[i]);
    }
    FILE *output = client->text != NULL ? client->text : stdout;
    if (fwrite(client->input, 1, (size_t)count, output) != (size_t)count) {
        perror("write client text");
        return -1;
    }
    return queue_read(client) == -1 ? -1 : 1;
}

static int print_chunk(struct client *client)
{
    unsigned char buffer[BUFFER_SIZE];
    size_t count = fread(buffer, 1, sizeof buffer, client->text);
    if (ferror(client->text)) {
        perror("read saved text");
        return -1;
    }
    if (fwrite(buffer, 1, count, stdout) != count) {
        perror("write stdout");
        return -1;
    }
    if (feof(client->text)) {
        fclose(client->text);
        client->text = NULL;
        if (fflush(stdout) == EOF) {
            perror("flush stdout");
            return -1;
        }
    }
    return 0;
}

static int register_client(struct client *slot, bool benchmark)
{
    pthread_mutex_lock(&incoming.lock);
    int fd = incoming.fd;
    bool failed = incoming.failed;
    incoming.fd = -1;
    if (fd != -1) {
        pthread_cond_signal(&incoming.available);
    }
    pthread_mutex_unlock(&incoming.lock);

    if (failed) {
        return -1;
    }
    if (fd == -1) {
        return 0;
    }
    if (slot == NULL) {
        fputs("Client limit reached\n", stderr);
        close(fd);
        return 1;
    }

    if (!benchmark) {
        FILE *text = tmpfile();
        if (text == NULL) {
            perror("tmpfile");
            close(fd);
            return -1;
        }
        if (setvbuf(text, slot->file_buffer, _IOFBF, sizeof slot->file_buffer) != 0) {
            fputs("Cannot configure the temporary file buffer\n", stderr);
            fclose(text);
            close(fd);
            return -1;
        }
        slot->text = text;
    }
    slot->fd = fd;
    if (queue_read(slot) == -1) {
        close(fd);
        if (slot->text != NULL) {
            fclose(slot->text);
        }
        return -1;
    }
    fprintf(stderr, "Client %d connected\n", fd);
    return 1;
}

static int serve_clients(const sigset_t *completions, bool benchmark)
{
    static struct client clients[MAX_CLIENTS];
    for (int i = 0; i < MAX_CLIENTS; ++i) {
        clients[i].fd = -1;
    }

    struct client *printing = NULL;
    struct timing timing = {0};
    for (;;) {
        struct client *free_slot = NULL;
        int progress = 0;
        bool busy = false;
        for (int i = 0; i < MAX_CLIENTS; ++i) {
            struct client *client = &clients[i];
            if (client->fd != -1) {
                int received = receive_chunk(client, &timing);
                if (received == -1) {
                    return EXIT_FAILURE;
                }
                progress |= received;
            }
            bool occupied = client->fd != -1 || client->text != NULL;
            if (free_slot == NULL && !occupied) {
                free_slot = client;
            }
            busy |= occupied;
            if (printing == NULL && client->fd == -1 && client->text != NULL) {
                printing = client;
            }
        }

        if (printing != NULL) {
            if (print_chunk(printing) == -1) {
                return EXIT_FAILURE;
            }
            if (printing->text == NULL) {
                printing = NULL;
            }
            progress = 1;
        }
        int accepted = register_client(free_slot, benchmark);
        if (accepted == -1) {
            return EXIT_FAILURE;
        }
        if (!progress && !accepted) {
            if (timing.running && !busy && finish_timing(&timing) == -1) {
                return EXIT_FAILURE;
            }
            int signo;
            int error = sigwait(completions, &signo);
            if (error != 0 && error != EINTR) {
                errno = error;
                perror("sigwait");
                return EXIT_FAILURE;
            }
        }
    }
}

int main(int argc, char **argv)
{
    bool benchmark = argc == 2 && strcmp(argv[1], "--benchmark") == 0;
    if (argc != 1 && !benchmark) {
        fprintf(stderr, "Usage: %s [--benchmark]\n", argv[0]);
        return EXIT_FAILURE;
    }
    const struct sockaddr_un address = {
        .sun_family = AF_UNIX,
        .sun_path = SOCKET_PATH
    };
    sigset_t blocked, original_mask;
    sigemptyset(&blocked);
    sigaddset(&blocked, SIGINT);
    sigaddset(&blocked, SIGTERM);
    sigaddset(&blocked, COMPLETION_SIGNAL);
    if (sigprocmask(SIG_BLOCK, &blocked, &original_mask) == -1) {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }
    struct sigaction action = {.sa_handler = remove_socket_and_exit};
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1 ||
        signal(SIGPIPE, SIG_IGN) == SIG_ERR) {
        perror("configure signals");
        return EXIT_FAILURE;
    }

    int listener = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listener == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    mode_t mask = umask(0077);
    int bound = bind(listener, (const struct sockaddr *)&address, sizeof address);
    int bind_error = errno;
    umask(mask);
    if (bound == -1) {
        errno = bind_error;
        perror("bind " SOCKET_PATH);
        close(listener);
        return EXIT_FAILURE;
    }

    int result = EXIT_FAILURE;
    if (listen(listener, MAX_CLIENTS) == -1) {
        perror("listen");
    } else {
        sigset_t completions;
        sigemptyset(&completions);
        sigaddset(&completions, COMPLETION_SIGNAL);
        sigset_t run_mask = original_mask;
        sigaddset(&run_mask, COMPLETION_SIGNAL);
        sigdelset(&run_mask, SIGINT);
        sigdelset(&run_mask, SIGTERM);
        int error = pthread_sigmask(SIG_SETMASK, &run_mask, NULL);
        pthread_t acceptor;
        if (error == 0) {
            error = pthread_create(&acceptor, NULL, accept_connections, &listener);
        }
        if (error != 0) {
            errno = error;
            perror("start connection thread");
        } else {
            fputs("Server ready (AIO)\n", stderr);
            result = serve_clients(&completions, benchmark);
        }
    }
    pthread_sigmask(SIG_BLOCK, &blocked, NULL);
    close(listener);
    if (unlink(SOCKET_PATH) == -1) {
        perror("unlink " SOCKET_PATH);
        return EXIT_FAILURE;
    }
    _exit(result);
}
