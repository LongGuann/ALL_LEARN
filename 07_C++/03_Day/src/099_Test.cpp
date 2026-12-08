#include <iostream>
#include <iterator>
#include <ostream>

int main(void) {
    int *str1 = new int[5]();
    for(int i = 0; i < 5; ++i) 
    {
        str1[i] =i;
        std::cout << str1[i] << std::endl;
    }
    int sum = 0;
    for(int i = 0; i < 5; ++i) {
        sum += str1[i];
        std::cout << sum << " ";
}
    std::cout << std::endl;
    
    delete [] str1;


    return 0;
}
