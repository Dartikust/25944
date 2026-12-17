#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static struct sockaddr_un addr;

static void stop_server(int sig)
{
    (void)sig;
    unlink(addr.sun_path);
    _exit(0);
}

int main(int argc, char *argv[])
{
    int server, client;
    char buf[4096];
    ssize_t n, i;
    const char *path;

    if (argc > 2) {
        fprintf(stderr, "Usage: %s [socket_path]\n", argv[0]);
        return 1;
    }
    path = (argc == 2) ? argv[1] : "s30";

    if (strlen(path) >= sizeof(addr.sun_path)) {
        fprintf(stderr, "Path too long\n");
        return 1;
    }

    addr.sun_family = AF_UNIX;
    strcpy(addr.sun_path, path);

    server = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server == -1) {
        perror("socket");
        return 1;
    }

    if (bind(server, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("bind");
        close(server);
        return 1;
    }

    signal(SIGINT, stop_server);
    signal(SIGTERM, stop_server);

    if (listen(server, 16) == -1) {
        perror("listen");
        close(server);
        unlink(addr.sun_path);
        return 1;
    }

    client = accept(server, NULL, NULL);
    if (client == -1) {
        perror("accept");
        close(server);
        unlink(addr.sun_path);
        return 1;
    }

    while ((n = read(client, buf, sizeof(buf))) > 0) {
        for (i = 0; i < n; i++)
            buf[i] = (char)toupper((unsigned char)buf[i]);
        if (write(STDOUT_FILENO, buf, (size_t)n) != n) {
            perror("write");
            break;
        }
    }
    if (n == -1)
        perror("read");

    close(client);
    close(server);
    unlink(addr.sun_path);
    return 0;
}