#include <sys/socket.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/un.h>
#include <unistd.h>
#include <string.h>

void remove_escape_sequences(char *str)
{
    int read_pos = 0;
    int write_pos = 0;

    while (str[read_pos] != '\0')
    {
        if ((unsigned char)str[read_pos] == 27)
        {
            if (str[read_pos + 1] == '[')
            {
                if (str[read_pos + 2] == 'A' ||
                    str[read_pos + 2] == 'B' ||
                    str[read_pos + 2] == 'C' ||
                    str[read_pos + 2] == 'D')
                {
                    read_pos += 3;
                    continue;
                }

                read_pos += 2;
                continue;
            }

            if (str[read_pos + 1] == 'O')
            {
                if (str[read_pos + 2] == 'A' ||
                    str[read_pos + 2] == 'B' ||
                    str[read_pos + 2] == 'C' ||
                    str[read_pos + 2] == 'D')
                {
                    read_pos += 3;
                    continue;
                }

                read_pos += 2;
                continue;
            }

            read_pos++;
            continue;
        }

        str[write_pos] = str[read_pos];
        write_pos++;
        read_pos++;
    }

    str[write_pos] = '\0';
}

int main(){
    int mysocket=socket(AF_UNIX, SOCK_STREAM, 0);
    if (mysocket==-1){
        perror("error in create socket");
    }
    struct sockaddr_un serveraddr;
    serveraddr.sun_family=AF_UNIX;
    strncpy(serveraddr.sun_path, "socket", sizeof(serveraddr.sun_path)-1);
    if (connect(mysocket, (struct sockaddr*)&serveraddr, sizeof(serveraddr))==-1){
        perror("error in connect");
    }
    char* str=(char*)malloc(sizeof(char)*100);
    printf("Input\n");
    while(fgets(str, 100, stdin)!=0)    {
	remove_escape_sequences(str);   
        write(mysocket, str, strlen(str)+1);
    }
    free(str);
    close(mysocket);
    exit(0);
}
