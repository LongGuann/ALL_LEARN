#include <stdio.h>
#include <stdlib.h>
#include "cJSON.h"

int main() {
    
    // NULL True Bool False Number Sting 
    cJSON *cjson_test = cJSON_CreateObject();
    cJSON_AddNullToObject(cjson_test, "girfreind");
    cJSON_AddTrueToObject(cjson_test, "isMarried");
    cJSON_AddFalseToObject(cjson_test, "isStudent");
    cJSON_AddBoolToObject(cjson_test, "isXXX", 1);
    cJSON_AddNumberToObject(cjson_test, "age", 17);
    cJSON_AddNumberToObject(cjson_test, "scores", 3.14);
    cJSON_AddStringToObject(cjson_test, "name", "nick");

    // 嵌套对象
    cJSON *address = cJSON_CreateObject();
    cJSON_AddStringToObject(address, "country", "China");
    cJSON_AddNumberToObject(address, "zipcode", 111111);
    cJSON_AddItemToObject(cjson_test, "address", address);

    // 嵌套数组
    cJSON *skills = cJSON_CreateObject();
    cJSON_AddItemToArray(skills, cJSON_CreateString("C"));
    cJSON_AddItemToArray(skills, cJSON_CreateString("Java"));
    cJSON_AddItemToArray(skills, cJSON_CreateString("Python"));
    cJSON_AddItemToObject(cjson_test, "skills", skills);

    char *str = cJSON_Print(cjson_test);

    printf("JSONstr:\n%s\n", str);

    return 0;
}


