#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <pwd.h>
#include <grp.h>
#include <time.h>
#include <libgen.h>

int main(int argc, char **argv) {
    if (argc < 2) {
        printf("Usage: %s path ...\n", argv[0]);
        return 1;
    }

    int result = 0;
    for (int i = 1; i < argc; i++) {
        struct stat info;
        /* lstat не переходит по символической ссылке. */
        if (lstat(argv[i], &info) == -1) {
            perror(argv[i]);
            result = 1;
            continue;
        }

        char rights[] = "?---------";
        if (S_ISREG(info.st_mode)) rights[0] = '-';
        if (S_ISDIR(info.st_mode)) rights[0] = 'd';

        /* Переводим биты доступа в rwx. */
        char letters[] = "rwxrwxrwx";
        for (int bit = 0; bit < 9; bit++) {
            if (info.st_mode & (0400 >> bit)) {
                rights[bit + 1] = letters[bit];
            }
        }

        struct passwd *owner = getpwuid(info.st_uid);
        struct group *group = getgrgid(info.st_gid);
        char *user = owner == NULL ? "?" : owner->pw_name;
        char *group_name = group == NULL ? "?" : group->gr_name;

        /* Размер выводим только для обычного файла. */
        char size[32] = "";
        if (S_ISREG(info.st_mode)) {
            snprintf(size, sizeof(size), "%lld", (long long)info.st_size);
        }
        char date[32];
        strftime(date, sizeof(date), "%Y-%m-%d %H:%M", localtime(&info.st_mtime));

        printf("%s %3lu %-16s %-16s %12s %s %s\n",
               rights, (unsigned long)info.st_nlink, user, group_name,
               size, date, basename(argv[i]));
    }
    return result;
}
