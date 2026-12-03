#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/wait.h>

/*
    父进程从键盘上输入数据, 发送给子进程, 
    父进程发送'exit'时, 子进程结束后父进程结束
*/
static void Test_1(void) {
    int fd[2];
    pipe(fd);

    pid_t pid = fork();
    if(pid == -1) {
        puts("fork is failed");
        return;
    } else if (pid == 0) {
        sleep(1);

        while(1) {
            char buf[100] = {0};
            read(fd[0], buf, sizeof buf - 1);
            printf("Child pid %d  make Father data : %s\n", getpid(), buf);

            if(strcmp(buf,"exit") == 0) {
                exit(1);
            }
        }
    } else {
        while(1) {
            char send_buf[100] = {0};
            printf("Father pid %d send Data to Child: ", getpid());

            fgets(send_buf, sizeof send_buf, stdin);
            send_buf[strcspn(send_buf, "\n")] = 0;

            write(fd[1], send_buf, strlen(send_buf));
            if(strcmp(send_buf, "exit") == 0) {
                break;
            }
        }
        usleep(1000);
    }

    int status;

    waitpid(EOF, &status, WCONTINUED);
    if(WIFEXITED(status))
        printf("Status: %d\n", WEXITSTATUS(status));

    return;
}

int main() {

     Test_1();

    return 0;
}
