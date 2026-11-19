#include "myhead.h"

static sem_t *sem_id;
static sem_t sem;
static int g_val = 0;

static void Test_01_PV操作(void) {
    sem_unlink("/sem_test");

    sem_id = sem_open("/sem_test", O_CREAT, 0666, 1);

    printf("semd_id : %p\n", sem_id);

    // P操作
    sem_wait(sem_id);
    puts("first use P");

    // V操作
    sem_post(sem_id);
    puts("fist use V");
}

void *start_routine_1(void *arg) {
    puts("Routine_1 start");

    // sem_wait(sem_id);   // P
    sem_wait(&sem);
    g_val = 100;        // 更改数据

    sleep(2);       // 延时后此时线程2已经更改了数据

    printf("Start_routine_1 g_Val: %d \n", g_val);
    // sem_post(sem_id);   // V
    sem_post(&sem);

    pthread_exit(NULL);
}

void *start_routine_2(void *arg) {
    puts("Routine_2 start");

    sleep(1);   // 延迟1s, 线程1优先赋值
    // sem_wait(sem_id);   // P 有名信号量操作

    sem_wait(&sem);
    g_val = 200;

    printf("Start_routine_2 g_Val: %d \n", g_val);
    // sem_post(sem_id);

    sem_post(&sem);

    pthread_exit(NULL);
}

static void Test_02_有名信号量解决数据踩踏(void) {

    // 全新创建一个有名信号量
    sem_unlink("/sem_test");

    sem_id = sem_open("/sem_test", O_CREAT, 0666, 1);

    printf("semd_id : %p\n", sem_id);

    // 创建一个线程
    pthread_t thread1;
    pthread_create(&thread1, NULL, start_routine_1, NULL);

    pthread_t thread2;
    pthread_create(&thread2, NULL, start_routine_2, NULL);

    // 等待子线程推出
    pthread_join(thread1, NULL);
    pthread_join(thread2, NULL);
}

static void Test_03_无名信号量解决数据踩踏(void) {

    // 全新创建一个无名信号量
    sem_init(&sem, 0 , 1);

    // 创建一个线程
    pthread_t thread1;
    pthread_create(&thread1, NULL, start_routine_1, NULL);

    pthread_t thread2;
    pthread_create(&thread2, NULL, start_routine_2, NULL);

    // 等待子线程推出
    pthread_join(thread1, NULL);
    pthread_join(thread2, NULL);
}



int main() {

    // Test_01_PV操作();

    //Test_02_有名信号量解决数据踩踏();

    Test_03_无名信号量解决数据踩踏();
    return 0;
}