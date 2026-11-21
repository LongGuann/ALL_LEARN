#define _FILE_OFFSET_BITS 64
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define BUFFER_SIZE 4096

// 只在整数百分比变化时刷新；全部检查通过后再显示100%。
static void show_progress(off_t copied, off_t total, int *last_percent) {
    double ratio = total > 0 ? 100.0 * (double)copied / (double)total : 0.0;
    int percent = ratio >= 99.0 ? 99 : (int)ratio;

    if (percent != *last_percent) {
        printf("\r复制进度：%3d%%（%jd / %jd 字节）",
               percent, (intmax_t)copied, (intmax_t)total);
        fflush(stdout);
        *last_percent = percent;
    }
}

// 用法：./copy_file 源文件 目标文件
// 复制内容不变的普通文件；目标文件必须不存在。
int main(int argc, char *argv[]) {
    if (argc != 3) {
        fprintf(stderr, "用法：%s 源文件 目标文件\n", argv[0]);
        return 1;
    }

    int src_fd = -1;
    int dst_fd = -1;
    int result = 1;
    int last_percent = -1;
    off_t total = 0;
    off_t copied = 0;
    char buf[BUFFER_SIZE];
    struct stat info;

    src_fd = open(argv[1], O_RDONLY);
    if (src_fd == -1) {
        perror("打开源文件失败");
        goto cleanup;
    }

    if (fstat(src_fd, &info) == -1) {
        perror("获取源文件信息失败");
        goto cleanup;
    }
    if (!S_ISREG(info.st_mode)) {
        fprintf(stderr, "源文件必须是普通文件。\n");
        goto cleanup;
    }

    // 移到文件末尾：返回值就是文件总字节数。
    total = lseek(src_fd, 0, SEEK_END);
    if (total == (off_t)-1) {
        perror("获取文件大小失败");
        goto cleanup;
    }

    // 获取大小后，必须回到开头，否则接下来的read会直接遇到文件末尾。
    if (lseek(src_fd, 0, SEEK_SET) == (off_t)-1) {
        perror("回到文件开头失败");
        goto cleanup;
    }

    // O_EXCL：只创建新文件，目标已存在就报错，也避免覆盖源文件。
    dst_fd = open(argv[2], O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (dst_fd == -1) {
        perror("创建目标文件失败");
        goto cleanup;
    }

    printf("文件大小：%jd 字节\n", (intmax_t)total);
    show_progress(copied, total, &last_percent);

    for (;;) {
        ssize_t nread = read(src_fd, buf, sizeof(buf));
        if (nread == -1) {
            if (errno == EINTR) {
                continue; // 被信号中断，重新读取。
            }
            perror("\n读取源文件失败");
            goto cleanup;
        }
        if (nread == 0) {
            break; // 到达文件末尾。
        }

        // 一次write可能没有写完当前这块数据，需要继续写剩余部分。
        size_t written = 0;
        while (written < (size_t)nread) {
            ssize_t nwrite = write(dst_fd, buf + written,
                                   (size_t)nread - written);
            if (nwrite == -1) {
                if (errno == EINTR) {
                    continue;
                }
                perror("\n写入目标文件失败");
                goto cleanup;
            }
            if (nwrite == 0) {
                fprintf(stderr, "\n写入没有取得进展，停止复制。\n");
                goto cleanup;
            }

            written += (size_t)nwrite;
            copied += (off_t)nwrite;
            show_progress(copied, total, &last_percent);
        }
    }

    if (copied != total) {
        fprintf(stderr, "\n源文件大小发生变化，请在文件内容不变时重新复制。\n");
        goto cleanup;
    }
    result = 0;

cleanup:
    if (dst_fd != -1 && close(dst_fd) == -1) {
        perror("\n关闭目标文件失败");
        result = 1;
    }
    if (src_fd != -1 && close(src_fd) == -1) {
        perror("\n关闭源文件失败");
        result = 1;
    }

    if (result == 0) {
        printf("\r复制进度：100%%（%jd / %jd 字节）\n复制完成。\n",
               (intmax_t)copied, (intmax_t)total);
    } else if (last_percent != -1) {
        puts("\n复制失败，目标文件可能不完整。");
    }

    return result;
}
