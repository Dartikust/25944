#define _XOPEN_SOURCE 700

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_LEN 256

struct Node {
    char *data;
    struct Node *next;
};

static void strip_control(char *s)
{
    char *src = s;
    char *dst = s;

    while (*src) {
        unsigned char c = (unsigned char)*src;

        if (c == 0x1b) {
            src++;
            if (*src == '[' || *src == 'O') {
                src++;
                while (*src && !((*src >= '@' && *src <= '~')))
                    src++;
                if (*src)
                    src++;
            }
            continue;
        }

        if (c == 0x7f || c == 0x08) {
            src++;
            continue;
        }

        *dst++ = *src;
        src++;
    }

    *dst = '\0';
}

static void free_list(struct Node *head)
{
    while (head) {
        struct Node *next = head->next;
        free(head->data);
        free(head);
        head = next;
    }
}

int main(void)
{
    printf("до %d символов\n", MAX_LEN);
    printf("  . — конец\n\n");

    struct Node *head = NULL, *tail = NULL;
    char buffer[MAX_LEN + 2];
    int lineno = 0;

    while (fgets(buffer, sizeof(buffer), stdin)) {
        size_t len = strlen(buffer);
        int truncated = 0;

        if (len == 0)
            continue;

        if (buffer[len - 1] != '\n' && !feof(stdin)) {
            truncated = 1;
            int c;
            while ((c = getchar()) != '\n' && c != EOF)
                ;
        } else {
            buffer[len - 1] = '\0';
        }

        strip_control(buffer);
        lineno++;

        if (buffer[0] == '.')
            break;

        if (strlen(buffer) > MAX_LEN || truncated) {
            printf("Line %d: overflow\n", lineno);
            continue;
        }

        struct Node *node = malloc(sizeof(struct Node));
        if (!node) { perror("malloc"); break; }

        node->data = malloc(strlen(buffer) + 1);
        if (!node->data) { perror("malloc"); free(node); break; }
        strcpy(node->data, buffer);

        node->next = NULL;
        if (!head) head = tail = node;
        else { tail->next = node; tail = node; }
    }

    printf("\n--- Строки в порядке ввода ---\n");
    for (struct Node *cur = head; cur; cur = cur->next)
        printf("[%s]\n", cur->data);

    free_list(head);
    return 0;
}