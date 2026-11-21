#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>

#define USER_NAME 20
#define USER_PASSWORD 20

int main() {
    
    // 注册
    char user_name[USER_NAME];
    char user_password[USER_PASSWORD];
    
    puts("欢迎来到用户注册");
    puts("请输入用户名:");
    fgets(user_name, sizeof(user_name), stdin);
    user_name[strcspn(user_name, "\n")] = 0;

    puts("请输入用户密码:");
    fgets(user_password, sizeof(user_password), stdin);
    user_password[strcspn(user_password, "\n")] = 0;

    int fd_user = open("user.txt", O_CREAT | O_RDWR | O_TRUNC, 0644);
    if(fd_user == -1) {
        perror("打开用户文件失败");
        return 1;
    }

    // char buf_user[USER_NAME] = {0};
    // 写入用户名
    write(fd_user, user_name, strlen(user_name));
    lseek(fd_user, strlen(user_name) + 1, SEEK_SET);

    // 写入用户密码
    write(fd_user, user_password, strlen(user_password));

    printf("用户%s成功注册\n", user_name);
    close(fd_user);
    
    // 登录
    char user_name_login[USER_NAME];
    char user_password_login[USER_PASSWORD];

    fd_user = open("user.txt", O_RDONLY);
    if(fd_user == -1) {
        perror("打开用户文件失败");
        return 1;
    }
    
    puts("欢迎进行用户登录");
    puts("请输入账户");
    fgets(user_name_login, sizeof(user_name_login), stdin);
    user_name_login[strcspn(user_name_login, "\n")] = 0;

    char buf_user_name[USER_NAME] = {0};
    read(fd_user, buf_user_name, sizeof(buf_user_name) - 1);

    if(strcmp(buf_user_name, user_name_login) != 0) {
        puts("账号输入错误");
        close(fd_user);
        return 1;
    }
    
    puts("请输入用户密码"); 
    fgets(user_password_login, sizeof(user_password_login), stdin);
    user_password_login[strcspn(user_password_login, "\n")] = 0;
    
    char buf_user_password[USER_PASSWORD] = {0};
    // 注册时在用户名后留了1个字节，密码从这里开始。
    lseek(fd_user, strlen(buf_user_name) + 1, SEEK_SET);
    read(fd_user, buf_user_password, sizeof(buf_user_password) - 1);
    
    if(strcmp(buf_user_password, user_password_login) != 0) {
        puts("密码输入错误");
        close(fd_user);
        return 1;
    }

    printf("用户%s登录成功\n", user_name_login);
    close(fd_user);
    



    return 0;
}
