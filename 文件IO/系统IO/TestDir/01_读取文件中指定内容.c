#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>

#define SIZE_MAX 100

int main() {

    /*移动光标产生找到good*/
    // int fd;
    // char buf[SIZE_MAX] = {0};

    // fd = open("1.txt", O_RDONLY);

    // lseek(fd, 11, SEEK_SET);
    // int n = read(fd, buf, sizeof(buf));

    // printf("%s\n", buf);

    /*查找并返回文件中的good
        文件内容：hello world good
        搜索目标：good
        输出结果：good
    */
   const char keyword[] = "good";
   const size_t keyword_len = sizeof(keyword) - 1;

   char buf[1024 + sizeof(keyword)];
   size_t keep = 0;

   int fd = open("1.txt", O_RDONLY);
   if(fd == -1) {
       perror("打开失败");
       return 1;
   }

   ssize_t n;

   //buf + keep 表示从数组 buf 的第 keep 个下标位置开始存放新读取的数据。
   while((n = read(fd, buf + keep, 1024)) > 0) {
       size_t len = keep + (size_t)n;
       buf[len] = '\0';
    //strstr() 用于在一个字符串中，查找另一个字符串第一次出现的位置。返回这个字符串首元素出现的地址
       char *pos = strstr(buf, keyword);

       if(pos != NULL) {
        // 匹配输出
           printf("%.*s\n", (int)keyword_len, pos);
           close(fd);
           return 0;
       }
       keep = len < keyword_len - 1 ? len : keyword_len - 1;

       //把 buf 最后 keep 个字节，复制到 buf 开头。
       memmove(buf, buf + len - keep, keep);
   }

   if(n == -1) {
       perror("读取失败\n");
   }else {
       puts("未找到");
   }

   close(fd);
   return n == -1 ? 1 : 0;
}