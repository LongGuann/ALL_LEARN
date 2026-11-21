#include <stdio.h>
#include <string.h>

#define NAME_MAX 20

// 部分学生信息存入本地文本
struct Student {
    char name[NAME_MAX];
    int age;
};

int main() {

    // 打开\保存\获取\查看\关闭
    struct Student student_manage[5];
    
    // 创建或打开学生信息文件
    FILE *student_fb = fopen("info.txt", "w+");
    if(student_fb == NULL) {
        perror("student_fb open is failed");
        return -1;
    }
    // 输入学生信息
    for(int i = 0; i < 5; i++) {
        printf("请输入学生姓名: ");
        fgets(student_manage[i].name, sizeof(student_manage[i].name), stdin);
        student_manage[i].name[strcspn(student_manage[i].name, "\n")] = 0;
        fprintf(student_fb, "%s ", student_manage[i].name);

        printf("请输入学生年龄: ");
        scanf("%d", &(student_manage[i].age));
        while(getchar() != '\n');
        fprintf(student_fb, "%d\n", student_manage[i].age);
    }

    // 写入学生信息
    // for(int i = 0; i < 5; i++) {
    //     fprintf(student_fb, "%s %d\n", student_manage[i].name, student_manage[i].age);
    // }

    fclose(student_fb);
    return 0;
}