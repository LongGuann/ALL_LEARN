#include <stdio.h>

typedef struct Student
{
    int Student_ID;
    int Student_Score;
    char Student_Name[20];
} Student_T;

int main(void)
{
    int Student_Num;
    if (scanf("%d", &Student_Num) != 1) {
        return 1;
    }

    Student_T student[50];              /* 题面保证 Student_Num <= 50，开固定大小 */

    for (int i = 0; i < Student_Num; i++) {
        if (scanf("%d %s %d", &student[i].Student_ID,
                            student[i].Student_Name,
                            &student[i].Student_Score) != 3) {
            return 1;                   /* 输入条数不够就直接退出，不用垃圾数据继续算 */
        }
    }

    int Sun_Add = 0;
    int Max_Score = 0;                      /* 先假定第 0 个学生是最高分 */
    int Min_Score = 0;                      /* 先假定第 0 个学生是最低分 */

    for (int i = 0; i < Student_Num; i++) {
        Sun_Add += student[i].Student_Score;
        if (student[i].Student_Score > student[Max_Score].Student_Score) {
            Max_Score = i;
        }
        if (student[i].Student_Score < student[Min_Score].Student_Score) {
            Min_Score = i;
        }
    }

    printf("平均分: %.1f\Student_Num", (double)Sun_Add / Student_Num);
    printf("最高分: %s (%d)\n", student[Max_Score].Student_Name, student[Max_Score].Student_Score);
    printf("最低分: %s (%d)\n", student[Min_Score].Student_Name, student[Min_Score].Student_Score);

    return 0;
}

