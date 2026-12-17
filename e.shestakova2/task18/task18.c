#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <pwd.h>
#include <grp.h>
#include <time.h>

static int show_file(const char *path)
{
    struct stat st;
    struct passwd *pw;
    struct group *gr;
    char permissions[10];
    char owner[32], group[32], size[32], date[32];
    char type;
    const char *name, *end;
    struct tm *tm_info;

    if (lstat(path, &st) == -1) {
        perror(path);
        return 1;
    }

    if (S_ISDIR(st.st_mode))
        type = 'd';
    else if (S_ISREG(st.st_mode))
        type = '-';
    else
        type = '?';

    permissions[0] = (st.st_mode & S_IRUSR) ? 'r' : '-';
    permissions[1] = (st.st_mode & S_IWUSR) ? 'w' : '-';
    permissions[2] = (st.st_mode & S_IXUSR) ? 'x' : '-';
    permissions[3] = (st.st_mode & S_IRGRP) ? 'r' : '-';
    permissions[4] = (st.st_mode & S_IWGRP) ? 'w' : '-';
    permissions[5] = (st.st_mode & S_IXGRP) ? 'x' : '-';
    permissions[6] = (st.st_mode & S_IROTH) ? 'r' : '-';
    permissions[7] = (st.st_mode & S_IWOTH) ? 'w' : '-';
    permissions[8] = (st.st_mode & S_IXOTH) ? 'x' : '-';
    permissions[9] = '\0';

    pw = getpwuid(st.st_uid);
    if (pw != NULL)
        snprintf(owner, sizeof(owner), "%s", pw->pw_name);
    else
        snprintf(owner, sizeof(owner), "%lu", (unsigned long)st.st_uid);

    gr = getgrgid(st.st_gid);
    if (gr != NULL)
        snprintf(group, sizeof(group), "%s", gr->gr_name);
    else
        snprintf(group, sizeof(group), "%lu", (unsigned long)st.st_gid);

    if (S_ISREG(st.st_mode))
        snprintf(size, sizeof(size), "%lld", (long long)st.st_size);
    else
        size[0] = '\0';

    tm_info = localtime(&st.st_mtime);
    if (tm_info != NULL)
        strftime(date, sizeof(date), "%Y-%m-%d %H:%M", tm_info);
    else
        snprintf(date, sizeof(date), "unknown");

    end = path + strlen(path);
    while (end > path + 1 && end[-1] == '/')
        end--;
    name = end;
    while (name > path && name[-1] != '/')
        name--;
    if (name == end && path[0] == '/')
        name = path;

    printf("%c%s %3lu %-12s %-12s %10s %s %.*s\n",
           type, permissions, (unsigned long)st.st_nlink,
           owner, group, size, date, (int)(end - name), name);
    return 0;
}

int main(int argc, char *argv[])
{
    int i, errors = 0;

    if (argc == 1)
        return show_file(".");

    for (i = 1; i < argc; i++)
        if (show_file(argv[i]) != 0)
            errors = 1;

    return errors;
}
