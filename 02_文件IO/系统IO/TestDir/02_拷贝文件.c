#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>

int main() {
    
    int fd = open("1.txt", O_RDONLY);
    int dst = open("2.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if(fd == -1) {
        puts("文件打开失败");
        return 1;
    }

    int total = lseek(fd, 0, SEEK_END);
    lseek(fd, 0, SEEK_SET);

    char buf[1];
    int n, copied = 0;
        
    while ((n = read(fd, buf, sizeof(buf))) > 0) {
        write(dst, buf, n);
        copied += n;

        // 4. 已复制大小 ÷ 总大小 × 100
        printf("\r复制进度：%.1f%%", 100.0 * copied / total);
        fflush(stdout);
    }

    printf("\n");
    close(fd);
    close(dst);
    return 0;
}

