#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>

int main(int argc, char *argv[]){
    pid_t child;
    pid_t result;
    int status;
    int output_error = 0;
    if (argc == 2 && (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0)){
        printf("Usage: %s file\n", argv[0]);
        return 0;
    }
    if (argc != 2 || argv[1][0] == '\0'){
        fprintf(stderr, "Usage: %s file\n", argv[0]);
        return 1;
    }
    child = fork();
    if (child == -1){
        perror("fork");
        return 1;
    }
    if (child == 0){
        execlp("cat", "cat", "--", argv[1], (char *)NULL);
        perror("execlp");
        _exit(127);
    }
    if (printf("Parent: waiting for child.\n") < 0 || fflush(stdout) == EOF){
        perror("stdout");
        output_error = 1;
    }
    do{
        result = waitpid(child, &status, 0);
    }
    while (result == -1 && errno == EINTR);
    if (result == -1){
        perror("waitpid");
        return 1;
    }
    if (printf("Parent: child finished.\n") < 0 || fflush(stdout) == EOF){
        perror("stdout");
        output_error = 1;
    }
    if (output_error){
        return 1;
    }
    if (WIFEXITED(status)){
        return WEXITSTATUS(status);
    }
    if (WIFSIGNALED(status)){
        return 128 + WTERMSIG(status);
    }
    return 1;
}