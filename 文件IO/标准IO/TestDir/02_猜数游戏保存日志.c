#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>

#define MAX_TRIES 7     // 最大猜数次数---7次
#define LOG_FILE "guess_game.txt"   // 文件名

int main() {

    FILE *fp = fopen(LOG_FILE, "a");
    if(fp == NULL) {
        perror("log ipen is failed");
        return 1;
    }

    // 2. 生成 1~100 的随机数。随机种子只需要设置一次。
    srand((unsigned int)time(NULL));
    int target = rand() % 100 + 1;  // 0~99 加 1，得到 1~100
    int guess;                    // 玩家输入的数字
    int count = 0;                // 已经输入的次数
    int win = 0;                  // 0 表示未猜中，1 表示猜中了
    time_t now = time(NULL);      // 当前时间

    // 写入日志
    fprintf(fp, "\n========== 猜数游戏开始 ==========\n");
    fprintf(fp, "开始时间：%s\n", ctime(&now));
    fprintf(fp, "生成的数字：%d\n最多输入次数: %d\n", target, MAX_TRIES);
    fflush(fp);  // 将暂存在输出缓冲区里的日志交给文件。

    // 开始进入游戏
    printf("猜一个 1~100 的整数，最多输入 %d 次\n", MAX_TRIES);
    printf("范围外的整数也计次；输入非整数时结束本局\n");

    while (count < MAX_TRIES && win == 0) {
        printf("第 %d 次, 请输入数字: ", count + 1);
        fflush(stdout);
        int ret = scanf("%d", &guess);

        ++count;  // 每次成功读到数字或遇到非整数，都算一次尝试。
        now = time(NULL);
        fprintf(fp, "\n第 %d 次输入时间：%s", count, ctime(&now));

        // scanf 返回 1，才说明成功读到了一个整数。
        if (ret != 1) {
            printf("输入不是整数，本局结束。\n");
            fprintf(fp, "输入：非整数；系统结果：输入错误，本局结束\n");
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
        fprintf(fp, "输入数字：%d; 系统结果：%s; 剩余次数: %d\n",
                guess, result, MAX_TRIES - count);
        fflush(fp);
    }

    // 5. 写入本局总结。
    now = time(NULL);
    fprintf(fp, "\n结束时间: %s", ctime(&now));
    fprintf(fp, "正确答案：%d\n实际输入次数: %d\n", target, count);
    if (win == 1) {
        fprintf(fp, "最终结果：成功猜中\n");
    } else {
        fprintf(fp, "最终结果：未猜中\n");
        if (count == MAX_TRIES) {
            printf("次数已用完\n");
            fprintf(fp, "结束原因：次数用完\n");
        }
    }
    fprintf(fp, "========== 猜数游戏结束 ==========\n");
    printf("游戏结束，答案是 %d, 实际输入 %d 次\n", target, count);

    // 6. 先检查写入是否出错，再关闭文件。
    int write_error = ferror(fp);
    if (fclose(fp) == EOF || write_error) {
        printf("保存日志失败\n");
        return 1;
    }
    printf("日志已保存到当前运行目录的 guess_game.txt\n");

    return 0;
}