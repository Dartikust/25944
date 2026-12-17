#if defined(__sun)
#define __EXTENSIONS__ 1
#endif
#define _POSIX_C_SOURCE 200809L

#include <aio.h>
#include <ctype.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>

#include "socket_io.h"

enum { MAX_CLIENTS = 64, READ_SIZE = 256, COMPLETION_SIGNAL = SIGUSR1 };

struct client {
    struct aiocb request;
    FILE *text;
    unsigned char buffer[READ_SIZE];
    int client_id;
};

static const char *socket_path;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t client_finished = PTHREAD_COND_INITIALIZER;
static struct client *clients[MAX_CLIENTS];
static sigset_t completions;
static int active;
static int failed;

static void stop_server(int signum)
{
    (void)unlink(socket_path);
    _exit(128 + signum);
}

static int queue_read(struct client *client)
{
    if (aio_read(&client->request) == 0) return 0;
    perror("aio_read");
    return -1;
}

static int print_text(FILE *text)
{
    unsigned char buffer[4096];
    size_t count;

    if (fseek(text, 0, SEEK_SET) != 0) {
        perror("rewind client text");
        return -1;
    }

    while ((count = fread(buffer, 1, sizeof(buffer), text)) > 0) {
        if (write_all(STDOUT_FILENO, buffer, count) == -1) {
            perror("write stdout");
            return -1;
        }
    }
    if (ferror(text)) {
        perror("read client text");
        return -1;
    }
    return 0;
}

static void finish_client(int slot, int error)
{
    struct client *client = clients[slot];

    close(client->request.aio_fildes);
    if (fclose(client->text) == EOF) {
        perror("close client text");
        error = 1;
    }
    free(client);
    clients[slot] = NULL;

    if (error) failed = 1;
    active--;
    (void)pthread_cond_signal(&client_finished);
}

static void reap_read(int slot)
{
    struct client *client = clients[slot];
    int error = aio_error(&client->request);
    ssize_t count;
    size_t start = 0;

    if (error == EINPROGRESS) return;
    if (error == -1) {
        perror("aio_error");
        stop_server(SIGTERM);
    }

    count = aio_return(&client->request);
    if (error == EINTR) {
        if (queue_read(client) == -1) finish_client(slot, 1);
        return;
    }
    if (error != 0 || count < 0) {
        if (error > 0) errno = error;
        perror("aio read");
        finish_client(slot, 1);
        return;
    }
    if (count == 0) {
        finish_client(slot, print_text(client->text) == -1);
        return;
    }

    if (client->client_id == -1) {
        client->client_id = demo_id(client->buffer[0]);
        if (client->client_id != 0) {
            fprintf(stderr, "[AIO] Клиент %d подключён, сокет %d.\n",
                    client->client_id, client->request.aio_fildes);
            start = 1;
        }
    }

    for (size_t i = start; i < (size_t)count; i++) {
        client->buffer[i] = (unsigned char)toupper(client->buffer[i]);
    }
    size_t length = (size_t)count - start;
    if (fwrite(client->buffer + start, 1, length, client->text) != length) {
        perror("write client text");
        finish_client(slot, 1);
        return;
    }

    if (queue_read(client) == -1) {
        finish_client(slot, 1);
    }
}

static void *collect_reads(void *unused)
{
    (void)unused;

    for (;;) {
        int signum;
        int error = sigwait(&completions, &signum);

        if (error != 0) {
            errno = error;
            perror("sigwait");
            stop_server(SIGTERM);
        }

        error = pthread_mutex_lock(&lock);
        if (error != 0) {
            errno = error;
            perror("pthread_mutex_lock");
            stop_server(SIGTERM);
        }
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (clients[i] != NULL) reap_read(i);
        }
        error = pthread_mutex_unlock(&lock);
        if (error != 0) {
            errno = error;
            perror("pthread_mutex_unlock");
            stop_server(SIGTERM);
        }
    }
    return NULL;
}

static int start_client(int fd)
{
    struct client *client = calloc(1, sizeof(*client));
    int slot = 0;
    int error;

    if (client == NULL) {
        perror("calloc");
        close(fd);
        return -1;
    }

    error = pthread_mutex_lock(&lock);
    if (error != 0) {
        errno = error;
        perror("pthread_mutex_lock");
        free(client);
        close(fd);
        return -1;
    }

    if (active == MAX_CLIENTS) {
        (void)pthread_mutex_unlock(&lock);
        fprintf(stderr, "Слишком много клиентов.\n");
        free(client);
        close(fd);
        return -1;
    }

    client->text = tmpfile();
    if (client->text == NULL) {
        perror("tmpfile");
        (void)pthread_mutex_unlock(&lock);
        free(client);
        close(fd);
        return -1;
    }

    while (clients[slot] != NULL) slot++;
    clients[slot] = client;
    active++;

    client->request.aio_fildes = fd;
    client->request.aio_buf = client->buffer;
    client->request.aio_nbytes = sizeof(client->buffer);
    client->request.aio_sigevent.sigev_notify = SIGEV_SIGNAL;
    client->request.aio_sigevent.sigev_signo = COMPLETION_SIGNAL;
    client->client_id = -1;

    if (queue_read(client) == -1) {
        finish_client(slot, 1);
        (void)pthread_mutex_unlock(&lock);
        return -1;
    }

    error = pthread_mutex_unlock(&lock);
    if (error != 0) {
        errno = error;
        perror("pthread_mutex_unlock");
        return -1;
    }
    return 0;
}

static int serve(int listener, int demo)
{
    pthread_t collector;
    int accepted = 0;
    int error;
    int status;

    sigemptyset(&completions);
    sigaddset(&completions, COMPLETION_SIGNAL);

    error = pthread_sigmask(SIG_BLOCK, &completions, NULL);
    if (error == 0) error = pthread_create(&collector, NULL, collect_reads, NULL);
    if (error != 0) {
        errno = error;
        perror("start AIO collector");
        return EXIT_FAILURE;
    }

    error = pthread_detach(collector);
    if (error != 0) {
        errno = error;
        perror("pthread_detach");
        return EXIT_FAILURE;
    }

    while (!demo || accepted < 2) {
        int fd = accept(listener, NULL, NULL);

        if (fd == -1) {
            if (errno == EINTR) continue;
            perror("accept");
            return EXIT_FAILURE;
        }
        if (start_client(fd) == -1 && demo) return EXIT_FAILURE;
        if (demo) accepted++;
    }

    error = pthread_mutex_lock(&lock);
    if (error != 0) {
        errno = error;
        perror("pthread_mutex_lock");
        return EXIT_FAILURE;
    }

    while (active != 0) {
        error = pthread_cond_wait(&client_finished, &lock);
        if (error != 0) {
            errno = error;
            perror("pthread_cond_wait");
            failed = 1;
            break;
        }
    }
    status = failed ? EXIT_FAILURE : EXIT_SUCCESS;

    error = pthread_mutex_unlock(&lock);
    if (error != 0) {
        errno = error;
        perror("pthread_mutex_unlock");
        return EXIT_FAILURE;
    }
    return status;
}

static int install_signals(void)
{
    struct sigaction action = {0};
    struct sigaction ignore = {0};

    action.sa_handler = stop_server;
    ignore.sa_handler = SIG_IGN;
    sigemptyset(&action.sa_mask);
    sigemptyset(&ignore.sa_mask);

    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1 ||
        sigaction(SIGHUP, &action, NULL) == -1 ||
        sigaction(SIGPIPE, &ignore, NULL) == -1) {
        return -1;
    }
    return 0;
}

int main(int argc, char *argv[])
{
    struct sockaddr_un address;
    int demo = argc > 1 && strcmp(argv[1], "--demo") == 0;
    int path_arg = demo ? 2 : 1;
    int listener = -1;
    int status = EXIT_FAILURE;
    int bound = 0;

    if (argc > path_arg + 1) {
        fprintf(stderr, "Использование: %s [--demo] [путь-к-сокету]\n", argv[0]);
        return EXIT_FAILURE;
    }

    socket_path = argc > path_arg ? argv[path_arg] : DEFAULT_SOCKET;
    if (make_address(&address, socket_path) == -1) {
        perror("socket path");
        return EXIT_FAILURE;
    }
    if (install_signals() == -1) {
        perror("sigaction");
        return EXIT_FAILURE;
    }

    listener = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listener == -1) {
        perror("socket");
        goto cleanup;
    }
    if (unlink(socket_path) == -1 && errno != ENOENT) {
        perror("unlink old socket");
        goto cleanup;
    }
    if (bind(listener, (struct sockaddr *)&address, sizeof(address)) == -1) {
        perror("bind");
        goto cleanup;
    }
    bound = 1;

    if (listen(listener, MAX_CLIENTS) == -1) {
        perror("listen");
        goto cleanup;
    }

    fprintf(stderr, "AIO-сервер ждёт клиентов: %s (Ctrl-C — выход).\n",
            socket_path);
    status = serve(listener, demo);

cleanup:
    if (listener != -1) close(listener);
    if (bound && unlink(socket_path) == -1 && errno != ENOENT) {
        perror("unlink socket");
        status = EXIT_FAILURE;
    }
    return status;
}
