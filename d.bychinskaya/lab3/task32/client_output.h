#ifndef CLIENT_OUTPUT_H
#define CLIENT_OUTPUT_H

#include <ctype.h>
#include <stdio.h>

#include "socket_io.h"

#define LINE_SIZE 1024

struct client_output {
    unsigned long number;
    size_t length;
    char line[LINE_SIZE + 1];
};

static void print_client_line(struct client_output *output)
{
    char label[64];
    int label_length = snprintf(label, sizeof(label), "[Клиент %lu] ", output->number);

    output->line[output->length++] = '\n';
    if (write_all(STDOUT_FILENO, label, (size_t)label_length) == -1 ||
        write_all(STDOUT_FILENO, output->line, output->length) == -1) {
        perror("write stdout");
    }
    output->length = 0;
}

static void append_client_data(struct client_output *output, const char *data, size_t length)
{
    for (size_t i = 0; i < length; i++) {
        if (data[i] == '\n') {
            print_client_line(output);
        } else {
            if (output->length == LINE_SIZE) {
                print_client_line(output);
            }
            output->line[output->length++] = (char)toupper((unsigned char)data[i]);
        }
    }
}

static void finish_client_output(struct client_output *output)
{
    if (output->length > 0) {
        print_client_line(output);
    }
}

#endif
