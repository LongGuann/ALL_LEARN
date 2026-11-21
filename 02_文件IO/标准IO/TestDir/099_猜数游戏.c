#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>

#define MAX_TRIES 7     // 最大猜数次数---7次
#define LOG_FILE "guess_game1.txt"   // 文件名

int main() {

    while(1) {
        puts("====游戏菜单====");
        puts("查看历史日志输入1");
        puts("开始游戏输入2");
        puts("直接退出输入3");

        int select = 0;
        scanf("%d", &select);
        switch (select)
        {
        case 1:
            FILE *fd_game = fopen(LOG_FILE, "r");
            if (fd_game == NULL)
            {
                perror("日志文件打开失败，可能还没有游戏记录");
                break;
            }
            fseek(fd_game, 0, SEEK_SET);
            char buf_log[1000];

            // fgets一次读一行，读到文件末尾就返回NULL，循环结束
            while (fgets(buf_log, sizeof(buf_log), fd_game) != NULL)
            {
                printf("%s", buf_log);
            }
            fclose(fd_game);
            break;
        case 2:
            fd_game = fopen(LOG_FILE, "a");   // 没有文件创建文件, 有文件从末尾续写
            if(fd_game == NULL) {
                perror("log open is failed");
                break;
            }

            srand((unsigned int)time(NULL));
            int target = rand() % 100 + 1;
            int guess;
            int count = 0;  // 已经输入次数计数
            int win = 0;    // 1 win 0 no win
            time_t now_time = time(NULL);

            // 写入日志
            int now_log = ftell(fd_game);
            fprintf(fd_game, "\n========游戏开始=======\n");
            fprintf(fd_game, "开始时间: %s\n", ctime(&now_time));
            fprintf(fd_game, "生成的数字: %d 最多输入次数: %d\n", target, MAX_TRIES);
            fflush(stdout);

            // 开始进入游戏
            printf("猜一个 1~100 的整数，最多输入 %d 次\n", MAX_TRIES);
            printf("范围外的整数也计次；输入非整数时结束本局\n");

            // 进入游戏循环
            while(count < MAX_TRIES && win == 0) {
                printf("第%d次, 请输入数字: ", count + 1);
                fflush(stdout);

                int ret = scanf("%d", &guess);  // 输入数字
                ++count;

                now_time = time(NULL);  // 记录当前输入数字的时间
                fprintf(fd_game, "第%d次输入时间: %s", count, ctime(&now_time));    // 将输入时间写入日志

                // 仅当ret == 1 正确返回一个数字
                if(ret != 1) {
                    puts("输入数字非正确类型,游戏结束");
                    fprintf(fd_game,"输入数字非正确类型; 系统结果:输入错误, 本局游戏结束\n");
                    break;
                }

                // 先判断结果，再把同一段结果分别显示和保存。
                const char *result;
                if (guess < 1 || guess > 100) {
                    result = "超出范围，请输入 1~100";
                } else if (guess < target) {
                    result = "猜小了";
                } else if (guess > target) {
                    result = "猜大了";
                } else {
                    result = "猜中了";
                    win = 1;
                }
                printf("%s\n", result);
                fprintf(fd_game, "输入数字：%d; 系统结果：%s; 剩余次数: %d\n",
                        guess, result, MAX_TRIES - count);
                fflush(fd_game);
            }

            // 游戏总结写入日志文件
            now_time = time(NULL);
            fprintf(fd_game, "\n结束时间: %s", ctime(&now_time));
            fprintf(fd_game, "正确答案：%d\n实际输入次数: %d\n", target, count);
            if (win == 1) {
                fprintf(fd_game, "最终结果：成功猜中\n");
            } else {
                fprintf(fd_game, "最终结果：未猜中\n");
                if (count == MAX_TRIES) {
                    printf("次数已用完\n");
                    fprintf(fd_game, "结束原因：次数用完\n");
                }
            }
            fprintf(fd_game, "========== 猜数游戏结束 ==========\n");
            printf("游戏结束，答案是 %d, 实际输入 %d 次\n", target, count);

            // 6. 先检查写入是否出错，再关闭文件。
            int write_error = ferror(fd_game);
            if (fclose(fd_game) == EOF || write_error) {
                printf("保存日志失败\n");
                break;
            }
            printf("日志已保存到当前运行目录的 guess_game.txt\n");
            
            puts("打印游戏日志: 输入1");
            puts("直接退出 输入2");
            puts("继续游戏输入1后继续");
            

            int flag = 0;
            if(scanf("%d", &flag) != 1) {
                return 0;
            }else {
                fd_game = fopen(LOG_FILE, "r");
                if (fd_game == NULL)
                {
                    perror("日志文件打开失败，可能还没有游戏记录");
                    break;
                }
                fseek(fd_game, now_log, SEEK_SET);
                char buf_log[1000];

                // fgets一次读一行，读到文件末尾就返回NULL，循环结束
                while (fgets(buf_log, sizeof(buf_log), fd_game) != NULL)
                {
                    printf("%s", buf_log);
                }
                fclose(fd_game);
                
            break;
        case 3:
            return 0;

        }
        }
    }
    
}
    



