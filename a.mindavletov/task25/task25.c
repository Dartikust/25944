#include <stdio.h>
#include <unistd.h>
#include <sys/wait.h>
#include <ctype.h>

int main(void) {
    int channel[2];
    if (pipe(channel) == -1) return 1;

    pid_t child = fork();
    if (child == -1) return 1;

    if (child == 0) {
        /* Ребёнок читает текст и меняет регистр. */
        close(channel[1]);
        FILE *input = fdopen(channel[0], "r");
        if (input == NULL) _exit(1);

        int symbol;
        while ((symbol = fgetc(input)) != EOF) {
            putchar(toupper((unsigned char)symbol));
            if (symbol == '\n') fflush(stdout);
        }
        fclose(input);
        fflush(stdout);
        _exit(0);
    }

    /* Родитель передаёт ввод в трубу. */
    close(channel[0]);
    FILE *output = fdopen(channel[1], "w");
    if (output == NULL) {
        close(channel[1]);
        waitpid(child, NULL, 0);
        return 1;
    }

    int symbol;
    while ((symbol = getchar()) != EOF) {
        fputc(symbol, output);
        if (symbol == '\n') fflush(output);
    }

    /* После закрытия записи ребёнок получит EOF. */
    fclose(output);
    waitpid(child, NULL, 0);
    return 0;
}
