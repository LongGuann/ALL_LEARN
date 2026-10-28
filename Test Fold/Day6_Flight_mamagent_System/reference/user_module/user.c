#include "user.h"
#include <time.h>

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

User *create_user_node(const char *username, const char *password)
{
    /* 先检查，后分配，避免参数错误路径漏掉已分配内存。 */
    if (!valid_text(username, USERNAME_CAP) ||
        !valid_text(password, PASSWORD_CAP))
        return NULL;
    User *user = malloc(sizeof *user);
    if (user == NULL)
        return NULL;
    snprintf(user->userName, sizeof user->userName, "%s", username);
    snprintf(user->passWord, sizeof user->passWord, "%s", password);
    INIT_LIST_HEAD(&user->list);
    INIT_LIST_HEAD(&user->subcribe_list);
    return user;
}

UserSubscribe *create_subscribe(const char *flight_number)
{
    if (!valid_text(flight_number, FLIGHT_NUMBER_CAP))
        return NULL;
    UserSubscribe *record = malloc(sizeof *record);
    if (record == NULL)
        return NULL;
    snprintf(record->flight_num, sizeof record->flight_num, "%s", flight_number);
    record->status = SUB_BOOKED;
    INIT_LIST_HEAD(&record->list);
    return record;
}

int user_register(User *users_head, const char *username, const char *password)
{
    if (users_head == NULL || !valid_text(username, USERNAME_CAP) ||
        !valid_text(password, PASSWORD_CAP))
        return fail("注册参数无效或长度不合规。");
    if (find_user(users_head, username) != NULL)
        return fail("用户名已存在。");
    User *user = create_user_node(username, password);
    if (user == NULL)
        return fail("创建用户失败。");
    list_add_tail(&user->list, &users_head->list);
    return 1;
}

User *user_logIn(User *users_head, const char *username, const char *password)
{
    if (users_head == NULL || !valid_text(username, USERNAME_CAP) ||
        !valid_text(password, PASSWORD_CAP))
        return NULL;
    User *user = find_user(users_head, username);
    if (user == NULL || strcmp(user->passWord, password) != 0)
        return NULL;
    /* 借用已有节点；登录不会新增用户，调用者也不能单独释放返回值。 */
    return user;
}

int user_logOut(User **current_user)
{
    if (current_user == NULL || *current_user == NULL)
        return 0;
    *current_user = NULL;
    return 1;
}

int user_del(User *users_head, User **current_user, const char *password)
{
    if (users_head == NULL || current_user == NULL || *current_user == NULL ||
        !valid_text(password, PASSWORD_CAP))
        return fail("请先登录，并输入当前账号密码。");

    /* 先按地址确认归属，避免删除头节点或另一个集合的用户。 */
    User *victim = NULL;
    User *pos;
    list_for_each_entry(pos, &users_head->list, list) {
        if (pos == *current_user) {
            victim = pos;
            break;
        }
    }
    if (victim == NULL)
        return fail("当前用户不属于该用户链表。");
    if (strcmp(victim->passWord, password) != 0)
        return fail("密码错误，账号保持不变。");

    UserSubscribe *record;
    list_for_each_entry(record, &victim->subcribe_list, list) {
        if (record->status != SUB_USED && record->status != SUB_CANCELLED)
            return fail("仍有有效预订或异常记录，请先处理，账号保持不变。");
    }

    destroy_subscribes(victim);
    list_del(&victim->list);
    *current_user = NULL;
    free(victim);
    return 1;
}

int user_subScribe(FlightSystem *system, User *current_user,
                   const char *flight_number)
{
    if (system == NULL || system->flights == NULL || current_user == NULL ||
        !valid_text(flight_number, FLIGHT_NUMBER_CAP))
        return fail("订票参数无效或用户未登录。");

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

int user_del_subScribe(FlightSystem *system, User *current_user,
                       const char *flight_number)
{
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

void user_find_flight(FlightSystem *system, const User *current_user)
{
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
