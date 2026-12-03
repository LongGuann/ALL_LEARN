#include <stdio.h>
#include <fcntl.h>
#include <sys/types.h>
#include "cJSON.h"



int main() {
    FILE *fp = fopen("./JSON/my_test.json", "r+");

    char str[1024] = {0};
    fread(str, 1024, 1, fp);

    printf("str = %s\n", str);
    
    cJSON *cjson_test = cJSON_Parse(str);
    
    cJSON *name = cJSON_GetObjectItem(cjson_test, "name");
    printf("%s\n", name->valuestring);

    cJSON *age = cJSON_GetObjectItem(cjson_test, "age");
    printf("%d\n", age->valueint);

    cJSON *address = cJSON_GetObjectItem(cjson_test, "address");
    cJSON *country = cJSON_GetObjectItem(address, "country");
    printf("%s\n", country->valuestring);

    cJSON *zipcode = cJSON_GetObjectItem(address, "zipcode");
    printf("%d\n", zipcode->valueint);

    cJSON *skills = cJSON_GetObjectItem(cjson_test, "skills");
    int length = cJSON_GetArraySize(skills);
    printf("%d\n", length);

    for(int i = 0; i < length; i++) {
        cJSON *item = cJSON_GetArrayItem(skills, i);
        printf("%s\n", item->valuestring);
    }
    
    return 0;
}
