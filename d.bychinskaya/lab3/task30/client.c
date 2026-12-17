#include "terminal_input.h"

static int sendDemo(int connection)
{
    static const char *const messages[] = {
        "hello world\n",
        "cat\n",
        "dog\n",
        "good morning\n",
        "apple\n",
        "banana\n",
        "coffee\n",
        "tea\n",
        "sun\n",
        "moon\n",
        "red\n",
        "green\n",
        "blue\n",
        "one two three\n",
        "hello again\n",
        "nice day\n",
        "test 123\n",
        "unix socket\n",
        "thank you\n",
        "goodbye\n"
    };

    for (size_t i = 0; i < sizeof(messages) / sizeof(messages[0]); i++) {
        if (i > 0)
            poll(NULL, 0, 500);

        if (writeAll(connection, (const unsigned char *)messages[i],
                     strlen(messages[i])) == -1) {
            perror("write socket");
            return EXIT_FAILURE;
        }
    }

    return EXIT_SUCCESS;
}

static int sendInput(int connection)
{
    unsigned char buffer[4096];

    for (;;) {
        ssize_t count = read(STDIN_FILENO, buffer, sizeof(buffer));

        if (count == 0)
            return EXIT_SUCCESS;

        if (count < 0) {
            if (errno == EINTR)
                continue;

            perror("read stdin");
            return EXIT_FAILURE;
        }

        if (writeAll(connection, buffer, (size_t)count) == -1) {
            perror("write socket");
            return EXIT_FAILURE;
        }
    }
}

int main(int argc, char *argv[])
{
    int demo = argc > 1 && strcmp(argv[1], "--demo") == 0;
    int pathIndex = demo ? 2 : 1;

    if (argc > pathIndex + 1) {
        fprintf(stderr, "usage: %s [--demo] [socket_path]\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char *path = argc > pathIndex
                     ? argv[pathIndex]
                     : DEFAULT_SOCKET;

    struct sockaddr_un address;

    if (makeAddress(&address, path) == -1) {
        perror("socket path");
        return EXIT_FAILURE;
    }

    if (signal(SIGPIPE, SIG_IGN) == SIG_ERR) {
        perror("signal");
        return EXIT_FAILURE;
    }

    int connection = socket(AF_UNIX, SOCK_STREAM, 0);

    if (connection == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    sleep(1);

    if (connect(connection, (struct sockaddr *)&address,
                sizeof(address)) == -1) {
        perror("connect");
        close(connection);
        return EXIT_FAILURE;
    }

    int status = demo ? sendDemo(connection) : EXIT_SUCCESS;

    if (status == EXIT_SUCCESS)
        status = isatty(STDIN_FILENO)
               ? sendTerminalInput(connection)
               : sendInput(connection);

    close(connection);
    return status;
}
