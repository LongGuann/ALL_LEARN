#include "user.h"

/* ---------用户模块 --------*/
/* 所有字符串参数都应是有效的、以 '\0' 结尾的 C 字符串。 */
static int valid_text(const char *text, size_t capacity)
{
    return text != NULL && text[0] != '\0' && strlen(text) < capacity;
}

static int fail(const char *message)
{
    puts(message);
    return 0;
}

static User *find_user(User *head, const char *name)
{
    User *pos;
    list_for_each_entry(pos, &head->list, list) {
        if (strcmp(pos->userName, name) == 0)
            return pos;
    }
    return NULL;
}

/* 同一航班允许多条历史记录，但只能有一条有效预订。 */
static UserSubscribe *find_active_subscribe(User *user, const char *number)
{
    UserSubscribe *pos;
    list_for_each_entry(pos, &user->subcribe_list, list) {
        if (pos->status == SUB_BOOKED && strcmp(pos->flight_num, number) == 0)
            return pos;
    }
    return NULL;
}

static int valid_inventory(const Flight *flight)
{
    return flight->total_seats > 0 && flight->remaining_seats >= 0 &&
           flight->remaining_seats <= flight->total_seats;
}

/* 时间按进程本地时区解释。mktime 会归一化日期，因此转换后必须比较。 */
static int departure_is_future(DataTime value)
{
    if (value.year < 1900 || value.year > 2100 ||
        value.month < 1 || value.month > 12 ||
        value.day < 1 || value.day > 31 ||
        value.hour < 0 || value.hour > 23 ||
        value.minute < 0 || value.minute > 59)
        return 0;

    struct tm calendar = {0};
    calendar.tm_year = value.year - 1900;
    calendar.tm_mon = value.month - 1;
    calendar.tm_mday = value.day;
    calendar.tm_hour = value.hour;
    calendar.tm_min = value.minute;
    calendar.tm_isdst = -1;

    time_t departure = mktime(&calendar);
    time_t now = time(NULL);
    if (departure == (time_t)-1 || now == (time_t)-1)
        return 0;
    if (calendar.tm_year != value.year - 1900 ||
        calendar.tm_mon != value.month - 1 ||
        calendar.tm_mday != value.day || calendar.tm_hour != value.hour ||
        calendar.tm_min != value.minute || calendar.tm_sec != 0)
        return 0;
    return difftime(departure, now) > 0;
}

static void destroy_subscribes(User *user)
{
    UserSubscribe *pos, *next;
    list_for_each_entry_safe(pos, next, &user->subcribe_list, list) {
        list_del(&pos->list);
        free(pos);
    }
}

void user_list_init(User *users_head)
{
    if (users_head == NULL)
        return;
    /* 只能对新头节点初始化；不能对已有数据的链表重复调用。 */
    users_head->userName[0] = '\0';
    users_head->passWord[0] = '\0';
    INIT_LIST_HEAD(&users_head->list);
    INIT_LIST_HEAD(&users_head->subcribe_list);
}



// 创建新的用户节点 ----> 参数一: 用户名 || 参数二: 用户密码
User *create_user_node(const char *username, const char *password) {
    User *newUserNode = malloc(sizeof(User));    // 为用户节点申请空间
    if(newUserNode == NULL) {
        printf("create_user_node is failed\n");
        return NULL;
    }

    if(username == NULL || password == NULL) {
        printf("注册参数无效\n");
        return 0;
    }

    // 向新用户节点写入数据   // snprintf() 按数组容量写入，并在这里保证字符串正确结束
   snprintf(newUserNode->userName,
         sizeof newUserNode->userName,
         "%s", username);

    snprintf(newUserNode->passWord,
         sizeof newUserNode->passWord,
         "%s", password);

    INIT_LIST_HEAD(&newUserNode->subcribe_list);    // 把新用户节点内部的两个“内核链表头”初始化为空链表
    INIT_LIST_HEAD(&newUserNode->list);

    return newUserNode;                 // 回传新建用户节点
}

// 创建用户预订记录 ---> 参数传入飞行航班号
UserSubscribe *create_subscribe(const char *flight_number) {
    UserSubscribe *userSubscribe = malloc (sizeof(UserSubscribe));
    if(userSubscribe == NULL) {
        printf("create_user_subscirbe is falied\n");
        return NULL;
    }

    // strncpy(userSubscribe->flight_num, flight_number, sizeof(userSubscribe->flight_num) - 1);
    snprintf(userSubscribe->flight_num,
         sizeof userSubscribe->flight_num,
         "%s", flight_number);
    userSubscribe->status = 0;  // 表示已经被预订

    INIT_LIST_HEAD(&userSubscribe->list);

    return userSubscribe;
}

// 用户注册
int user_register(User *users_head, const char *username, const char *password) {

    if(username == NULL || password == NULL || users_head == NULL) {
        printf("注册参数无效\n");
        return 0;
    }

    if (username[0] == '\0' || password[0] == '\0') {
        printf("用户名或密码不能为空。\n");
        return 0;
    }

    if(strlen(username) >= USERNAME_CAP ||
       strlen(password) >= PASSWORD_CAP) {
        printf("用户名或密码长度不合规\n");
        return 0;
    }

    User *pos;
    list_for_each_entry(pos, &(users_head->list), list) {
        if(strcmp(pos->userName, username) == 0) {
            printf("用户名已存在 \n");
            return 0;
        }
    }

    User *new_user = create_user_node(username, password);
    if(new_user == NULL) {
        printf("用户创建失败\n");
        return 0;
    }

    // 用户创建成功后将用户加入用户链表中
    list_add_tail(&new_user->list, &users_head->list);

    printf("用户%s注册成功!\n", new_user->userName);
    return 1;
}



// 用户登录
User *user_logIn(User *users_head, const char *username, const char *password) {

    if(users_head == NULL || username == NULL || password == NULL) {
        printf("登录参数无效\n");
        return NULL;
    }
    // 后续可以封装一个判断有效参数的函数valid_text(const char *text, size_t capacity)
    if (username[0] == '\0' || password[0] == '\0' ||
        strlen(username) >= USERNAME_CAP ||
        strlen(password) >= PASSWORD_CAP) {
        printf("用户名或密码格式无效。\n");
        return NULL;
    }
    // 后续可以封装一个发现用户函数 返回pos用user来收, 最终在登录函数中返回user节点
    User *pos;
    list_for_each_entry(pos, &(users_head->list), list) {
        if(strcmp(pos->userName, username) == 0 && strcmp(pos->passWord, password) == 0) {
            printf("用户%s登录成功\n", pos->userName);
            return pos;
        }
    }
    printf("用户名或密码错误\n");
    return NULL;
 
}

// 用户退出登录    调用方式 user_logOut(&current_user);
// 使用 User **，是因为你需要修改调用者的指针。如果函数接收 User *，在内部写 current_user = NULL，只会改变局部副本。
int user_logOut(User **current_user) {

    if(current_user == NULL || *current_user == NULL) {
        return 0;
    }

    *current_user = NULL;

    // 用户退出登录可以参考用户登录后, current_user = NULL; ---> 用户仍然保留在注册链表当中, 之后可以再次登录
    return 1;
}

// 用户注销
int user_del(User *users_head, User **current_user, const char *password){
    if(current_user == NULL || *current_user == NULL) {
        return 0;
    }
    
    return 1;
}

// 用户航班预订
int user_subScribe(FlightSystem *system, User *current_user, const char *flight_number) {

    if(system == NULL || system->flights == NULL || current_user == NULL) {
        printf("参数无效\n");
        return 0;
    }
    // 后续可以封装一个判断有效参数的函数valid_text(const char *text, size_t capacity)
    if (current_user->userName[0] == '\0' || current_user->passWord[0] == '\0' ||
        strlen(current_user->userName) >= USERNAME_CAP ||
        strlen(current_user->passWord) >= PASSWORD_CAP) {
        printf("用户名或密码格式无效。\n");
        return NULL;
    }

    Flight *flight = findFlightByNumber(system, flight_number);
    if (flight == NULL)
        return fail("航班不存在。");
    if ((flight->flight_status != 0 && flight->flight_status != 1) ||
        !departure_is_future(flight->departure_time))
        return fail("航班状态或出发时间不允许预订。");
    if (!valid_inventory(flight) || flight->remaining_seats == 0)
        return fail("航班已满或座位数据异常。");
    if (find_active_subscribe(current_user, flight_number) != NULL)
        return fail("已存在该航班的有效预订。");

    /* 分配可能失败，必须在扣库存前完成；后续操作不再分配内存。 */
    UserSubscribe *record = create_subscribe(flight_number);
    if (record == NULL)
        return fail("创建预订记录失败，余票保持不变。");
    list_add_tail(&record->list, &current_user->subcribe_list);
    flight->remaining_seats--;
    return 1;
}

// 用户航班取消预订
int user_del_subScribe(FlightSystem *system, User *current_user, const char *flight_number) {

    if (system == NULL || system->flights == NULL || current_user == NULL ||
        !valid_text(flight_number, FLIGHT_NUMBER_CAP))
        return fail("退订参数无效或用户未登录。");
    UserSubscribe *record = find_active_subscribe(current_user, flight_number);
    if (record == NULL)
        return fail("当前用户没有该航班的有效预订。");
    Flight *flight = findFlightByNumber(system, flight_number);
    if (flight == NULL || !valid_inventory(flight) ||
        flight->remaining_seats >= flight->total_seats)
        return fail("关联航班或座位数据异常，订单与余票保持不变。");

    record->status = SUB_CANCELLED;
    flight->remaining_seats++;
    return 1;
}


// 用户航班查询
void user_find_flight(FlightSystem *system, const User *current_user) {

    if (system == NULL || system->flights == NULL || current_user == NULL) {
        puts("请先登录，并确认航班系统已初始化。");
        return;
    }
    if (current_user->subcribe_list.next == &current_user->subcribe_list) {
        puts("暂无预订记录。");
        return;
    }
    const UserSubscribe *record;
    list_for_each_entry(record, &current_user->subcribe_list, list) {
        const char *status = record->status == SUB_BOOKED ? "已预订" :
                             record->status == SUB_USED ? "已使用" :
                             record->status == SUB_CANCELLED ? "已取消" : "异常";
        printf("订单航班：%s，状态：%s\n", record->flight_num, status);
        Flight *flight = findFlightByNumber(system, record->flight_num);
        if (flight != NULL)
            displayFlight(flight);
        else
            puts("关联航班不存在；保留此订单供检查。");
    }
}

int user_flight_is_referenced(User *users_head, const char *flight_number)
{
    if (users_head == NULL || !valid_text(flight_number, FLIGHT_NUMBER_CAP))
        return 1;
    User *user;
    list_for_each_entry(user, &users_head->list, list) {
        UserSubscribe *record;
        list_for_each_entry(record, &user->subcribe_list, list) {
            if (strcmp(record->flight_num, flight_number) == 0)
                return 1;
        }
    }
    return 0;
}

void user_list_destroy(User *users_head, User **current_user)
{
    if (users_head == NULL)
        return;
    if (current_user != NULL)
        *current_user = NULL;
    User *pos, *next;
    list_for_each_entry_safe(pos, next, &users_head->list, list) {
        destroy_subscribes(pos);
        list_del(&pos->list);
        free(pos);
    }
}

