#define _GNU_SOURCE
#define _POSIX_C_SOURCE 200809L
#define __EXTENSIONS__ 1
#include <aio.h>
#include <sys/file.h>

#include "server_socket.h"

#ifdef O_ASYNC
#define ASYNC_FLAG O_ASYNC
#else
#define ASYNC_FLAG FASYNC
#endif

struct client {
    int fd;
    FILE *output;
    struct aiocb request;
    unsigned char buffer[BUFFER_SIZE];
};

static struct client clients[MAX_CLIENTS];

static int start_read(struct client *client)
{
    memset(&client->request, 0, sizeof client->request);
    client->request.aio_fildes = client->fd;
    client->request.aio_buf = client->buffer;
    client->request.aio_nbytes = sizeof client->buffer;
    client->request.aio_sigevent.sigev_notify = SIGEV_SIGNAL;
    client->request.aio_sigevent.sigev_signo = SIGRTMIN;
    if (aio_read(&client->request) == -1) {
        perror("aio_read");
        return -1;
    }
    return 0;
}

static int accept_ready(int listener, int *to_accept)
{
    for (int i = 0; i < MAX_CLIENTS && *to_accept != 0; ++i) {
        if (clients[i].fd != -1)
            continue;

        int fd = accept_retry(listener);
        if (fd == -1) {
            if (would_block())
                return 0;
            if (errno == ECONNABORTED) {
                --i;
                continue;
            }
            perror("accept");
            return -1;
        }

        /* Some systems inherit the listener's flags on accept. */
        int flags = fcntl(fd, F_GETFL);
        if (flags == -1 || fcntl(fd, F_SETFL, flags & ~(O_NONBLOCK | ASYNC_FLAG)) == -1) {
            perror("fcntl client");
            close(fd);
            return -1;
        }
        clients[i].fd = fd;
        if (start_read(&clients[i]) == -1)
            return -1;
        if (*to_accept > 0)
            --*to_accept;
    }
    return 0;
}

static int save_text(struct client *client, size_t size)
{
    if (client->output == NULL) {
        client->output = tmpfile();
        if (client->output == NULL) {
            perror("tmpfile");
            return -1;
        }
    }

    uppercase(client->buffer, size);
    if (write_all(fileno(client->output), client->buffer, size) == -1) {
        perror("write temporary file");
        return -1;
    }
    return 0;
}

static int print_client(struct client *client)
{
    if (client->output == NULL)
        return 0;

    int fd = fileno(client->output);
    if (lseek(fd, 0, SEEK_SET) == -1) {
        perror("lseek temporary file");
        return -1;
    }
    for (;;) {
        ssize_t count = read_retry(fd, client->buffer, sizeof client->buffer);
        if (count == 0)
            return 0;
        if (count == -1) {
            perror("read temporary file");
            return -1;
        }
        if (print_text(client->buffer, (size_t)count) == -1)
            return -1;
    }
}

static int read_completed(struct client *client)
{
    int error = aio_error(&client->request);
    if (error == EINPROGRESS)
        return 0;
    if (error == -1) {
        perror("aio_error");
        return -1;
    }

    ssize_t count = aio_return(&client->request);
    if (error == EINTR)
        return start_read(client);
    if (error != 0 || count == -1) {
        if (error != 0)
            errno = error;
        perror("asynchronous socket read");
    } else if (count > 0) {
        if (save_text(client, (size_t)count) == -1)
            return -1;
        return start_read(client);
    }

    /* A completed stream is printed as one contiguous block. */
    if (print_client(client) == -1)
        return -1;
    if (client->output != NULL) {
        if (fclose(client->output) == EOF) {
            perror("close temporary file");
            return -1;
        }
        client->output = NULL;
    }
    close(client->fd);
    client->fd = -1;
    return 1;
}

static int serve(int listener, const sigset_t *events, int limit)
{
    for (int i = 0; i < MAX_CLIENTS; ++i)
        clients[i].fd = -1;

    int to_accept = limit;
    int to_finish = limit;
    while (to_finish != 0) {
        /* Check the backlog at startup and after reads that may free slots. */
        if (accept_ready(listener, &to_accept) == -1)
            return 1;

        int event;
        int error = sigwait(events, &event);
        if (error != 0) {
            errno = error;
            perror("sigwait");
            return 1;
        }
        if (event == SIGIO)
            continue;

        for (int i = 0; i < MAX_CLIENTS; ++i) {
            if (clients[i].fd == -1)
                continue;
            int result = read_completed(&clients[i]);
            if (result == -1)
                return 1;
            if (result == 1 && to_finish > 0)
                --to_finish;
        }
    }
    return 0;
}

int main(int argc, char **argv)
{
    const char *path;
    int limit;
    if (server_options(argc, argv, &path, &limit) == -1)
        return 1;

    sigset_t events;
    sigemptyset(&events);
    sigaddset(&events, SIGIO);
    sigaddset(&events, SIGRTMIN);
    if (sigprocmask(SIG_BLOCK, &events, NULL) == -1) {
        perror("sigprocmask");
        return 1;
    }

#ifdef __GLIBC__
    /* A pending socket read may occupy a worker even for an idle client. */
    struct aioinit config = {
        .aio_threads = MAX_CLIENTS,
        .aio_num = MAX_CLIENTS,
        .aio_idle_time = 1
    };
    aio_init(&config);
#endif

    int listener = open_listener(path, MAX_CLIENTS);
    if (listener == -1)
        return 1;

    int flags = fcntl(listener, F_GETFL);
    if (flags == -1 || fcntl(listener, F_SETOWN, getpid()) == -1 ||
        fcntl(listener, F_SETFL, flags | O_NONBLOCK | ASYNC_FLAG) == -1) {
        perror("fcntl listener");
        close(listener);
        return 1;
    }
    if (limit > 0)
        fputs("Listening\n", stderr);
    int status = serve(listener, &events, limit);
    close(listener);
    return status;
}
