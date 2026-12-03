#include "kernel_list.h"
#include "list_ext.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SIZE_USERNAME 100
#define SIZE_PASSWORD 100

typedef struct User {
    char username[SIZE_USERNAME];
    char password[SIZE_PASSWORD];

    struct list_head list;
} User_t;

User_t *create_user(const char *username, const char *password) {
    User_t *node = malloc(sizeof(User_t));
    strcpy(node->username, username);
    strcpy(node->password, password);

    return node;
}

User_t *create_user_link() {
    User_t *node = malloc(sizeof(User_t));
    strcpy(node->username, "");
    strcpy(node->password, "");

    INIT_LIST_HEAD(&node->list); 
}

int main(int argc, char **argv) {
    User_t *users = create_user_link();

    list_add_tail(&(create_user("Java", "123")->list), &users->list);
     User_t *pos;
     list_for_each_entry(pos, &users->list, list){
        printf("pos = %p %s\n", pos, pos->username);
     }

    return 0;
}

