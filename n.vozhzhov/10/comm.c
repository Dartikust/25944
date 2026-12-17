#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>

int main(int argc, char *argv[]){
    pid_t pid;
    pid_t res;
    int st;
    int err_out = 0;
    if (argc == 2 && (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0)){
        printf("Usage: %s command [argument ...]\n", argv[0]);
        return 0;
    }
    if (argc < 2 || argv[1][0] == '\0'){
        fprintf(stderr, "Usage: %s command [argument ...]\n", argv[0]);
        return 1;
    }
    pid = fork();
    if (pid == -1){
        perror("fork");
        return 1;
    }
    if (pid == 0){
        execvp(argv[1], &argv[1]);
        perror("execvp");
        _exit(errno == ENOENT ? 127 : 126);
    }
    do{
        res = waitpid(pid, &st, 0);
    }
    while (res == -1 && errno == EINTR);
    if (res == -1){
        perror("waitpid");
        return 1;
    }
    if (WIFEXITED(st)){
        if (printf("Child exit code: %d\n", WEXITSTATUS(st)) < 0 || fflush(stdout) == EOF){
            perror("stdout");
            err_out = 1;
        }
        if (err_out){
            return 1;
        }
        return WEXITSTATUS(st);
    }
    if (WIFSIGNALED(st)){
        if (printf("Child terminated by signal: %d\n", WTERMSIG(st)) < 0 || fflush(stdout) == EOF){
            perror("stdout");
            err_out = 1;
        }
        if (err_out){
            return 1;
        }
        return 128 + WTERMSIG(st);
    }
    return 1;
}