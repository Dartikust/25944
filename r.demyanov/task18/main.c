#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <pwd.h>
#include <grp.h>
#include <time.h>

int print_file_info(const char *path)
{
    struct stat st;

    if (lstat(path, &st) == -1) {
        perror(path);
        return 1;
    }

    char type = '?';

    if (S_ISDIR(st.st_mode)) {
        type = 'd';
    } else if (S_ISREG(st.st_mode)) {
        type = '-';
    }

    char perms[10];
    perms[0] = (st.st_mode & S_IRUSR) ? 'r' : '-';
    perms[1] = (st.st_mode & S_IWUSR) ? 'w' : '-';
    perms[2] = (st.st_mode & S_IXUSR) ? 'x' : '-';
    perms[3] = (st.st_mode & S_IRGRP) ? 'r' : '-';
    perms[4] = (st.st_mode & S_IWGRP) ? 'w' : '-';
    perms[5] = (st.st_mode & S_IXGRP) ? 'x' : '-';
    perms[6] = (st.st_mode & S_IROTH) ? 'r' : '-';
    perms[7] = (st.st_mode & S_IWOTH) ? 'w' : '-';
    perms[8] = (st.st_mode & S_IXOTH) ? 'x' : '-';
    perms[9] = '\0';

    char user_buf[32], group_buf[32];

    snprintf(user_buf, sizeof(user_buf), "%lu",
             (unsigned long)st.st_uid);
    snprintf(group_buf, sizeof(group_buf), "%lu",
             (unsigned long)st.st_gid);

    struct passwd *pw = getpwuid(st.st_uid);
    struct group *gr = getgrgid(st.st_gid);

    const char *user = (pw != NULL) ? pw->pw_name : user_buf;
    const char *group = (gr != NULL) ? gr->gr_name : group_buf;

    char size_buf[32] = "";

    if (S_ISREG(st.st_mode)) {
        snprintf(size_buf, sizeof(size_buf), "%lld",
                 (long long)st.st_size);
    }

    char time_buf[32] = "?";
    struct tm *tm_info = localtime(&st.st_mtime);

    if (tm_info != NULL) {
        if (strftime(time_buf, sizeof(time_buf),
                     "%b %d %H:%M", tm_info) == 0) {
            strcpy(time_buf, "?");
        }
    }

    const char *end = path + strlen(path);

    while (end > path + 1 && end[-1] == '/') {
        end--;
    }

    const char *name = end;

    while (name > path && name[-1] != '/') {
        name--;
    }

    if (name == end) {
        name = path;
    }

    int name_len = (int)(end - name);

    if (printf("%c%s %3lu %-10s %-10s %10s %s %.*s\n",
               type, perms, (unsigned long)st.st_nlink,
               user, group, size_buf, time_buf,
               name_len, name) < 0) {
        perror("printf");
        return 1;
    }

    return 0;
}

int main(int argc, char *argv[])
{
    if (argc < 2) {
        return print_file_info(".");
    }

    int result = 0;

    for (int i = 1; i < argc; i++) {
        if (print_file_info(argv[i]) != 0) {
            result = 1;
        }
    }

    return result;
}