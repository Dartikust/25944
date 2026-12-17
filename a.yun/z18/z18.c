#define _POSIX_C_SOURCE 200809L
#include <grp.h>
#include <inttypes.h>
#include <libgen.h>
#include <limits.h>
#include <pwd.h>
#include <stdio.h>
#include <sys/stat.h>
#include <time.h>

static void format_mode(mode_t mode, char text[11])
{
    const mode_t bits[] = {
        S_IRUSR, S_IWUSR, S_IXUSR,
        S_IRGRP, S_IWGRP, S_IXGRP,
        S_IROTH, S_IWOTH, S_IXOTH
    };
    const char permissions[] = "rwxrwxrwx";

    text[0] = '?';
    if (S_ISDIR(mode))
        text[0] = 'd';
    else if (S_ISREG(mode))
        text[0] = '-';

    for (size_t i = 0; i < sizeof bits / sizeof bits[0]; ++i)
        text[i + 1] = (mode & bits[i]) ? permissions[i] : '-';
    text[10] = '\0';
}

static int list_file(char *path)
{
    struct stat info;
    if (lstat(path, &info) == -1) {
        perror(path);
        return 1;
    }

    char mode[11];
    format_mode(info.st_mode, mode);

    char owner_id[sizeof(uintmax_t) * CHAR_BIT + 1];
    char group_id[sizeof(uintmax_t) * CHAR_BIT + 1];
    const struct passwd *owner = getpwuid(info.st_uid);
    const struct group *group = getgrgid(info.st_gid);
    snprintf(owner_id, sizeof owner_id, "%ju", (uintmax_t)info.st_uid);
    snprintf(group_id, sizeof group_id, "%ju", (uintmax_t)info.st_gid);

    char size[sizeof(intmax_t) * CHAR_BIT + 1] = "";
    if (S_ISREG(info.st_mode))
        snprintf(size, sizeof size, "%jd", (intmax_t)info.st_size);

    char date[32];
    struct tm modified;
    if (localtime_r(&info.st_mtime, &modified) == NULL ||
        strftime(date, sizeof date, "%Y-%m-%d %H:%M:%S", &modified) == 0) {
        fprintf(stderr, "%s: cannot format modification time\n", path);
        return 1;
    }

    return printf("%s %4ju %-16s %-16s %12s %s  %s\n",
                  mode, (uintmax_t)info.st_nlink,
                  owner ? owner->pw_name : owner_id,
                  group ? group->gr_name : group_id,
                  size, date, basename(path)) < 0;
}

int main(int argc, char **argv)
{
    int status = 0;
    if (argc == 1) {
        char current_directory[] = ".";
        status = list_file(current_directory);
    }

    for (int i = 1; i < argc; ++i)
        status |= list_file(argv[i]);

    if (fflush(stdout) == EOF || ferror(stdout)) {
        perror("stdout");
        return 1;
    }
    return status;
}
