#define _XOPEN_SOURCE 600
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <pwd.h>
#include <grp.h>
#include <time.h>
#include <libgen.h>

static char file_type(mode_t mode)
{
    if (S_ISDIR(mode))
        return 'd';
    if (S_ISREG(mode))
        return '-';
    return '?';
}

static void print_permissions(mode_t mode, mode_t r, mode_t w, mode_t x)
{
    printf("%c%c%c",
           (mode & r) ? 'r' : '-',
           (mode & w) ? 'w' : '-',
           (mode & x) ? 'x' : '-');
}

static void print_account(const char *name, uintmax_t id)
{
    if (name != NULL)
        printf("%-12s ", name);
    else
        printf("%-12ju ", id);
}

static int print_entry(char *path)
{
    struct stat info;
    struct tm *modified;
    struct passwd *owner;
    struct group *group;
    char date[32];

    if (lstat(path, &info) == -1) {
        perror(path);
        return -1;
    }

    modified = localtime(&info.st_mtime);
    if (modified == NULL ||
        strftime(date, sizeof(date), "%b %d %H:%M", modified) == 0) {
        fprintf(stderr, "%s: cannot format modification time\n", path);
        return -1;
    }

    putchar(file_type(info.st_mode));
    print_permissions(info.st_mode, S_IRUSR, S_IWUSR, S_IXUSR);
    print_permissions(info.st_mode, S_IRGRP, S_IWGRP, S_IXGRP);
    print_permissions(info.st_mode, S_IROTH, S_IWOTH, S_IXOTH);
    printf(" %3ju ", (uintmax_t)info.st_nlink);

    owner = getpwuid(info.st_uid);
    print_account(owner != NULL ? owner->pw_name : NULL,
                  (uintmax_t)info.st_uid);

    group = getgrgid(info.st_gid);
    print_account(group != NULL ? group->gr_name : NULL,
                  (uintmax_t)info.st_gid);

    if (S_ISREG(info.st_mode))
        printf("%10jd ", (intmax_t)info.st_size);
    else
        printf("%10s ", "");

    printf("%s %s\n", date, basename(path));
    return 0;
}

int main(int argc, char *argv[])
{
    int result = EXIT_SUCCESS;
    int i;
    if (argc < 2) {
        fprintf(stderr, "Usage: %s file...\n", argv[0]);
        return EXIT_FAILURE;
    }
    for (i = 1; i < argc; i++) {
        if (print_entry(argv[i]) == -1)
            result = EXIT_FAILURE;
    }
    return result;
}