#include <stdio.h>
#include <stdlib.h>
#include <time.h>

int main(void) {
    /* PST: UTC-8. */
    setenv("TZ", "PST8", 1);
    tzset();

    time_t now = time(NULL);
    struct tm *local = localtime(&now);
    char text[80];

    if (local == NULL) return 1;
    strftime(text, sizeof(text), "%Y-%m-%d %H:%M:%S %Z", local);
    puts(text);
    return 0;
}
