#include "myhead.h"

static void Demo_03(void);

static void *start_routine(void *arg);

static void Test_1(void);

static void Test_2(void);

int main() {

    // Test_1();

    // Test_2();

    Demo_03();

    return 0;
}

static void *start_routine(void *arg) {

    //printf("子线程start\n");
    printf("子线程 start: %d\n", *((int *)arg));
    sleep(1);
    printf("子线程 ent: %d\n", *((int *)arg));

    static int val = 111;

    pthread_exit(&val); // 线程推出并传递退出值

    // printf("start_routine agr: %d\n", *((int *)arg));
}

static void Test_1(void) {
    
    pthread_t thread;   // 创建一个线程
    int ret = pthread_create(&thread, NULL, start_routine, NULL);
    if(ret != 0) {
        puts("pthread_create is failed");
        return;
    }
    while (1)
    {
        printf("主线程继续\n");
        sleep(2);
    }
    
}

// 验证一个进程中的线程上限
static void Test_2(void) {
    puts("main start....");

    int val = 100;
    int ret;
    int count = 0;
    

    while (1)
    {    
        pthread_t thread;   // 创建一个线程
        ret = pthread_create(&thread, NULL, start_routine, &val);
        if(ret != 0) {
            puts("pthread_create is failed");
            break;
        }
        printf("count: %d\n", count++);
    }
    pause();
    puts("main end...");
    return;
}


// 线程回收 Demo3
static void Demo_03(void) {
    int count = 10;

    pthread_t thread;   // 创建一个线程
    int ret = pthread_create(&thread, NULL, start_routine, &count);
        if(ret != 0) {
            puts("pthread_create is failed");
            return;
        }
        printf("主线程 Start\n");
        // pthread_join(thread, NULL); // 阻塞等待子线程推出

        void *p = NULL;
        pthread_join(thread, &p);   // 阻塞等待子线程推出 回收接合线程
        printf("主线程 End %d\n", *(int *)p);
}
