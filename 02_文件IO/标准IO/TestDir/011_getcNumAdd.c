#include "myhead.h"
int main() {
    FILE *fp = fopen("num.txt", "r");
    int ch, sum = 0;
    while((ch = fgetc(fp)) != -1) {
        if(ch >= '0' && ch <= '9') {
            unsigned git = (unsigned)(ch - '0');
            sum += git;
        }
    }

    printf("%d\n",sum);
    fclose(fp);
    return 0;
}