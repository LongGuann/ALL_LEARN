#include <stdio.h>
#include <sys/types.h>
#include <unistd.h>

int main() {
    int a = 10;
    pid_t pid = fork();

    if(pid > 0) {
        while(1) {
            printf("父进程 getppid%d getpid%d childpid%d\n", getppid(), getpid(), pid);
            printf("Dad before a: %d\n", a++);
            printf("Dad after a: %d\n", a);
            sleep(2);
        }
    } else if(pid == 0) {
        while(1) {
            printf("子进程 getpid%d gitppid%d\n", getpid(), getppid());
            printf("Child before a: %d\n", a--);
            printf("Child after a: %d\n", a);
            sleep(3);
        }
    } else if(pid == -1) 
    printf("frok is failed");

    return 0;
}
