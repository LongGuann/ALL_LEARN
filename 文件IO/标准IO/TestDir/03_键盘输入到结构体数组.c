#include <stdio.h>
#include <string.h>

// 键盘输入信息到结构体数组 然后保存到文件中, 之后在文件运行时候加载出来

#define NAME_MAX 20
#define STUDENT_NUM 5

// 部分学生信息存入本地文本
struct Student {
    char name[NAME_MAX];
    int age;
};

void student_create(FILE *student_fb, struct Student *student_manage, int student_num) {
        // 输入学生信息
    for(int i = 0; i < student_num; i++) {
        printf("请输入学生姓名: ");
        fgets(student_manage[i].name, sizeof(student_manage[i].name), stdin);
        student_manage[i].name[strcspn(student_manage[i].name, "\n")] = 0;
        fprintf(student_fb, "%s ", student_manage[i].name);

        printf("请输入学生年龄: ");
        scanf("%d", &(student_manage[i].age));
        while(getchar() != '\n');
        fprintf(student_fb, "%d\n", student_manage[i].age);
    }
}

void open_student_info(FILE *student_fb) {
    puts("当前学生数据为:");
    fseek(student_fb, 0, SEEK_SET);
    char buf_student[100] = {0};
    fread(buf_student, 100, 1, student_fb);
    printf("%s\n", buf_student);
}

int main() {

    // 打开\保存\获取\查看\关闭
    struct Student student_manage[STUDENT_NUM];
    
    // 创建或打开学生信息文件
    FILE *student_fb = fopen("info1.txt", "w+");
    if(student_fb == NULL) {
        perror("student_fb open is failed");
        return -1;
    }

    // 后续可以选择学生输入数量
    // int student_num = 0;
    // if(scanf("%d", student_num) != 1)  {
    //     perror("输入参数错误");
    //     return -1;
    // }else 
    student_create(student_fb,student_manage, STUDENT_NUM);

    open_student_info(student_fb);


    fclose(student_fb);
    return 0;
}

