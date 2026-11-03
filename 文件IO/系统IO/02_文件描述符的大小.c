#include <stdio.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <error.h>
#include <unistd.h>

int main() {

    int fd;
    while (1){
        fd = open("Test.txt", O_RDWR);
        printf("%d\n",fd);
        if(fd == -1) break;
        close(fd);
    }
    

    return 0;
}