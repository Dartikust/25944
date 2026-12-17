#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

int main(int argc, char *argv[])
{
    int fd, status, rc = 0, mandatory;
    int mode_changed = 0;
    char command[4096];
    struct stat st;
    struct flock lock;
    mode_t old_mode, new_mode;

    if (argc != 3 ||
        (strcmp(argv[1], "advisory") != 0 &&
         strcmp(argv[1], "mandatory") != 0)) {
        fprintf(stderr, "Usage: %s advisory|mandatory FILE\n", argv[0]);
        return 1;
    }
    mandatory = strcmp(argv[1], "mandatory") == 0;

    if (strchr(argv[2], '\'') != NULL ||
        strchr(argv[2], '\n') != NULL ||
        snprintf(command, sizeof(command), "vi '%s'", argv[2]) >=
            (int)sizeof(command)) {
        fprintf(stderr, "Unsupported filename\n");
        return 1;
    }

    fd = open(argv[2], O_RDWR);
    if (fd == -1) {
        perror("open");
        return 1;
    }

    if (fstat(fd, &st) == -1) {
        perror("fstat");
        close(fd);
        return 1;
    }

    if (!S_ISREG(st.st_mode)) {
        fprintf(stderr, "Not a regular file\n");
        close(fd);
        return 1;
    }

    old_mode = st.st_mode & 07777;
    new_mode = old_mode;

    if (mandatory) {
        new_mode = (old_mode | S_ISGID) & ~S_IXGRP;
    } else if ((old_mode & S_ISGID) &&
               !(old_mode & S_IXGRP)) {
        new_mode = old_mode & ~S_ISGID;
    }

    if (new_mode != old_mode) {
        if (fchmod(fd, new_mode) == -1) {
            perror("fchmod");
            close(fd);
            return 1;
        }
        mode_changed = 1;

        close(fd);
        fd = open(argv[2], O_RDWR);
        if (fd == -1) {
            perror("reopen");
            chmod(argv[2], old_mode);
            return 1;
        }
    }

    memset(&lock, 0, sizeof(lock));
    lock.l_type = F_WRLCK;
    lock.l_whence = SEEK_SET;
    lock.l_start = 0;
    lock.l_len = 0;

    if (fcntl(fd, F_SETLK, &lock) == -1) {
        if (errno == EACCES || errno == EAGAIN)
            fprintf(stderr, "File is already locked\n");
        else
            perror("fcntl");
        rc = 1;
        goto cleanup;
    }

    printf("%s lock acquired. Opening vi...\n", argv[1]);
    fflush(stdout);

    status = system(command);

    if (status == -1 || !WIFEXITED(status) ||
        WEXITSTATUS(status) != 0) {
        fprintf(stderr, "Editor failed\n");
        rc = 1;
    }

    lock.l_type = F_UNLCK;

    if (fcntl(fd, F_SETLK, &lock) == -1) {
        perror("unlock");
        rc = 1;
    } else {
        puts("Lock released");
    }

cleanup:
    if (mode_changed && fchmod(fd, old_mode) == -1) {
        perror("restore permissions");
        rc = 1;
    }

    close(fd);
    return rc;
}
