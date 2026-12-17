#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>

void print_uids(const char *stage){
    printf("[%s] Real UID: %d, Effective UID: %d\n", stage, (int)getuid(), (int)geteuid());
}

void try_open_file(const char *filepath){
    FILE *fp = fopen(filepath, "r");
    if (fp == NULL){
        perror("  fopen error");
    }else{
        printf("  Файл успешно открыт!\n");
        fclose(fp);
    }
}

int main(){
    const char *filepath = "data.txt";

    print_uids("До сброса привилегий");
    try_open_file(filepath);

    if (setuid(getuid()) != 0){
        perror("Ошибка вызова setuid");
        return EXIT_FAILURE;
    }

    print_uids("После сброса привилегий");
    try_open_file(filepath);

    return EXIT_SUCCESS;
}