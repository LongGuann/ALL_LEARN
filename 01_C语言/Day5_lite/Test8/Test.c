#include <stdio.h>


/*有一条长阶梯，若每步跨2阶，则最后剩1阶；  若每步跨3阶，则最后剩2阶；
             若每步跨5阶，则最后剩4阶；  每步跨6阶，则最后剩5阶；
             只有每次跨7阶，则最后才正好1阶不剩. 
        写一个函数，计算这样的阶梯最少有多少级台阶*/
int GetPhaseNum() {
    int num = 0;
    while(1) {
        if(num % 2 == 1 && num % 3 == 2 && num % 5 == 4 && num % 6 == 5 && num % 7 == 0) {
            return num;
        }
        num++;
    }
    
}


int main() {
    printf("%d\n", GetPhaseNum());
    return 0;
}