#ifndef __EXTENSIONS__
#define __EXTENSIONS__ 1
#endif
#define _POSIX_C_SOURCE 200112L

#include <grp.h>
#include <inttypes.h>
#include <libgen.h>
#include <pwd.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>

int main(int argc, char *argv[])
{
    struct stat info;
    struct passwd *owner;
    struct group *group;
    struct tm *date;
    char date_text[32];
    char permissions[11];
    const char letters[] = "rwxrwxrwx";
    /* Биты прав для владельца, группы и остальных пользователей. */
    const mode_t bits[] = {
        S_IRUSR, S_IWUSR, S_IXUSR,
        S_IRGRP, S_IWGRP, S_IXGRP,
        S_IROTH, S_IWOTH, S_IXOTH
    };
    int i;
    int j;
    int failed = 0;

    /* Проверяем, что передано хотя бы одно имя файла. */
    if (argc < 2) {
        fprintf(stderr, "Usage: %s file [files ...]\n", argv[0]);
        return 1;
    }

    for (i = 1; i < argc; i++) {
        /* Получаем сведения о файле, не переходя по символической ссылке. */
        if (lstat(argv[i], &info) == -1) {
            perror(argv[i]);
            failed = 1;
            continue;
        }

        /* Формируем тип файла и строку прав доступа. */
        permissions[0] = S_ISDIR(info.st_mode) ? 'd' :
                         S_ISREG(info.st_mode) ? '-' : '?';
        for (j = 0; j < 9; j++)
            permissions[j + 1] = (info.st_mode & bits[j]) ? letters[j] : '-';
        permissions[10] = '\0';

        /* Преобразуем время изменения файла в строку. */
        date = localtime(&info.st_mtime);
        if (date == NULL ||
            strftime(date_text, sizeof(date_text), "%Y-%m-%d %H:%M", date) == 0) {
            fputs("Cannot format modification time.\n", stderr);
            failed = 1;
            continue;
        }

        /* Выводим тип, права и количество жёстких ссылок. */
        printf("%s %3ju ", permissions, (uintmax_t)info.st_nlink);

        /* Находим имя владельца по UID; если его нет, печатаем UID. */
        owner = getpwuid(info.st_uid);
        if (owner != NULL)
            printf("%-12s ", owner->pw_name);
        else
            printf("%-12ju ", (uintmax_t)info.st_uid);

        /* Находим имя группы по GID; если его нет, печатаем GID. */
        group = getgrgid(info.st_gid);
        if (group != NULL)
            printf("%-12s ", group->gr_name);
        else
            printf("%-12ju ", (uintmax_t)info.st_gid);

        /* Размер указываем только для обычного файла. */
        if (S_ISREG(info.st_mode))
            printf("%12jd ", (intmax_t)info.st_size);
        else
            printf("%12s ", "");

        /* Завершаем строку датой и именем файла без пути. */
        printf("%s %s\n", date_text, basename(argv[i]));
    }

    return failed;
}
