#include "myhead.h"

#define BMPDIR "./bmp"

int main() {

    // system("pwd");  // 命令输入功能函数 当前路径下执行pwd

    char bmp_dirname[100][512] = {0};
    int count = 0;

    DIR *dirfp = opendir(BMPDIR);
    if(dirfp == NULL) {
        perror("open dir is error");
        return -1;
    }

    while(1) {
        struct dirent *info = readdir(dirfp);
        if(info == NULL) break;
        const char *ext = strrchr(info->d_name, '.');
        printf("d_name: %s\n", info->d_name);
        if(info->d_name[0] != '.' && info->d_type == DT_REG){
            if(count >= 100) break;
            if(ext == NULL || strcmp(ext, ".bmp") != 0) continue;
            snprintf(bmp_dirname[count++], sizeof(bmp_dirname[0]), "%s/%s", BMPDIR, info->d_name);
        }
    }

    for(int i = 0; i < count; i++) {
        printf("bmp_dirname[%d]: %s\n", i, bmp_dirname[i]);
    }

    closedir(dirfp);
    return 0;
}