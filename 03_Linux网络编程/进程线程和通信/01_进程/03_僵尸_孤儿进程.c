#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <errno.h>

void Test_僵尸(void) {
    pid_t pid = fork();
    if(pid > 0) {
        int count = 0;
        printf("parent pid: %d\n", getpid());

        while(1) {
            sleep(3);
            printf("count: %d\n", count++);
        }
    } else if(pid == 0) {
        printf("child pid: %d\n", getpid());
        exit(1);
    }
}

void Test_孤儿(void) {
    printf("-----start------");

    int id = fork();
    if(id > 0) {
        printf("Father pid\n");
        sleep(1);
        printf("Father pid :%d, ppid: %d\n", getpid(), getppid());
    } else if(id == 0) {
        puts("Child pid");
        sleep(10);
        printf("Child pid :%d, ppid :%d\n", getpid(), getppid());
    }
}

void Test_1(void) {
    pid_t pid_1 = fork();

    if(pid_1 == -1) {
        puts("fork error");
        return;
    } else if (pid_1 > 0) {
        sleep(1);
        printf("Father: %d world\n", getpid());
        pid_t pid_2 = fork();

        if(pid_2 == -1) {
            puts("fork error");
            return;
        } else if (pid_2 > 0) {
            sleep(1);
            puts("Father2 end");

        } else if(pid_2 == 0) {
            printf("Child2 :%d ...\n", getpid());
        }
    } else if (pid_1 == 0) {
        printf("child 1: %d, hello\n", getpid());
    }
}

void Test_waitpid(void) {
    pid_t id = fork();
    if(id > 0) 
        printf("Father: %d\n", getpid());
        else if(id == 0) {
            printf("chaild pid %d running...\n",getpid());
            pause();    // 阻塞等待信号到来
        }
    
        // 等待子进程退出, 获取子进程状态
        int status;
        waitpid(0, &status, WUNTRACED);

        // 子进程正常退出, 则宏为真
        if(WIFEXITED(status)) 
            printf("status :%hhu\n", WEXITSTATUS(status));
        if(WIFSTOPPED(status))
            printf("status: %hhu\n", WSTOPSIG(status));
}

/*
    产生进程扇, 并打印pid, 父进程最后打印pid;
*/
static void Home_work1(void) {

    const int pid_num = 5;
    int create = 0;

    for(int i = 0; i <= pid_num; i++) {
        pid_t pid = fork();

        if(pid == 0) {
            printf("Child Pid: %d\n", getpid());
            exit(0);
        }

        create++;
    }

        // 父进程等待所有已创建的子进程退出
    while (create > 0) {
        if (wait(NULL) > 0) {
            create--;
        }
    }

    printf("Father PID: %d\n", getpid());
}

/*
    产生一个进程链, 进程派生一个子进程后父进程打印pid, 然后退出
                  子进程派生子子进程, 子进程打印pid,然后退出
    实现两个版本, 版本一: 父进程先打印, PID递增
                版本二: 子进程先打印, pid递减
*/
static void Home_work2(const int select, const int count) {
    if(select > 2 && select < 1) return;
    pid_t id;

    switch (select)
    {
    case 1: // 父进程先打印
        for(int i = 0; i <= count - 1; i++) {
            id = fork();

            if(id > 0) {
                printf("Father:%d PID: %d\n", i, getpid());exit(1);
            } else if (id == 0) {
                //wait(NULL);
                //printf("Child pid: %d\n", getpid());
            }
        }
        printf("Child pid: %d\n", getpid());
        break;
    case 2: // 子进程先打印
        for(int i = 0; i <= count - 1; i++) {
            id = fork();

            if(id > 0) {
                wait(NULL);
                printf("Father:%d PID: %d\n", i, getpid());exit(1);
            } // else if (id == 0) {}
        }

        printf("Child pid: %d\n", getpid());
        break;
    default:
        break;
    }
}

int main() {

    // Test_僵尸();

    // Test_孤儿();

    // Test_1();

    // Test_waitpid();

    // Home_work1();

    Home_work2(1, 5);
    return 0;
}