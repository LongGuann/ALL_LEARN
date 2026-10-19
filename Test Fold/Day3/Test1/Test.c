#include <stdio.h>

int Number_Add (const int);
int Fibonacci_sequence (int);
void Fib(int);
static unsigned long fib_memo(int);

int main(){

    //printf("%d ", Number_Add(100));

    //Fib(10);

    //Fibonacci_sequence(30);

    fib_memo(30);

    return 0;
}

// 数字求和
int Number_Add (const int a){
    return a == 1 ? 1 : Number_Add(a -1) + a; 
}

// 斐波那契数列  1 1 2 3 5 8.......
int Fibonacci_sequence (int a) {   ///  层层递归,调用在30层时已经270w次
    return a <= 1 ? a : Fibonacci_sequence(a - 1) + Fibonacci_sequence(a - 2);
}

void Fib(int num){
    for (size_t i =0; i < num; i++)
    {
        printf("%d ", Fibonacci_sequence(i));
    }
}

static unsigned long fib_memo(int n) {  // 仅仅计算需要计算的递归值..采用静态数组的形式只需要进行29次调用即可计算出所需的数列
    static unsigned long memo[64];      /* static：函数返回后它还在，可以当缓存 */
    if (n >= 64) return 0;              /* 越界保护 */
    if (n < 2) return (unsigned long)n;
    if (memo[n] != 0) return memo[n];   /* 算过了，直接给 —— 不再递归 */
    memo[n] = fib_memo(n - 1) + fib_memo(n - 2);
    printf("%d ", (int)memo[n]);
    return memo[n];
}

