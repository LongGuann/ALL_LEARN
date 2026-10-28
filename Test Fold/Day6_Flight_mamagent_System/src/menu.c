#include "menu.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>

/* 输入辅助函数：成功返回 1；EOF 或输入流错误返回 0。 */
static int read_text(const char *prompt, char *text, size_t capacity)
{
    for (;;) {
        if (feof(stdin) || ferror(stdin))
            return 0;
        fputs(prompt, stdout);
        fflush(stdout);
        if (fgets(text, (int)capacity, stdin) == NULL)
            return 0;
        char *newline = strchr(text, '\n');
        if (newline != NULL) {
            *newline = '\0';
        } else {
            /* 再读一个字符，区分恰好达到长度上限与超长输入。 */
            int ch = getchar();
            if (ch != '\n' && ch != EOF) {
                do {
                    ch = getchar();
                } while (ch != '\n' && ch != EOF);
                printf("输入过长，最多允许 %zu 字节，请重新输入。\n", capacity - 1);
                continue;
            }
            if (ferror(stdin))
                return 0;
        }
        for (size_t i = 0; text[i] != '\0'; ++i) {
            if (!isspace((unsigned char)text[i]))
                return 1;
        }
        puts("输入不能为空，请重新输入。");
    }
}

static int at_end(const char *text)
{
    while (isspace((unsigned char)*text))
        ++text;
    return *text == '\0';
}

static int read_integer(const char *prompt, int minimum, int maximum, int *value)
{
    char text[128];
    while (read_text(prompt, text, sizeof text)) {
        char *end;
        errno = 0;
        long number = strtol(text, &end, 10);
        if (end != text && errno != ERANGE && at_end(end) &&
            number >= minimum && number <= maximum) {
            *value = (int)number;
            return 1;
        }
        printf("请输入 %d 到 %d 之间的整数。\n", minimum, maximum);
    }
    return 0;
}

static int read_price(const char *prompt, float *price)
{
    char text[128];
    while (read_text(prompt, text, sizeof text)) {
        char *end;
        errno = 0;
        float number = strtof(text, &end);
        if (end != text && errno != ERANGE && at_end(end) &&
            isfinite(number) && number >= 0.0f) {
            *price = number;
            return 1;
        }
        puts("票价必须是大于或等于 0 的有限数字。");
    }
    return 0;
}

static int read_datetime(DataTime *value)
{
    static const int minimum[] = {1900, 1, 1, 0, 0};
    static const int maximum[] = {2100, 12, 31, 23, 59};
    static const int month_days[] = {31, 28, 31, 30, 31, 30,
                                     31, 31, 30, 31, 30, 31};
    char text[128];
    while (read_text("请输入出发时间（年 月 日 时 分）: ", text, sizeof text)) {
        int parts[5];
        int valid = 1;
        char *cursor = text;
        for (int i = 0; i < 5; ++i) {
            char *end;
            errno = 0;
            long number = strtol(cursor, &end, 10);
            if (end == cursor || errno == ERANGE ||
                number < minimum[i] || number > maximum[i] ||
                (i < 4 && !isspace((unsigned char)*end))) {
                valid = 0;
                break;
            }
            parts[i] = (int)number;
            cursor = end;
        }
        if (valid && at_end(cursor)) {
            int year = parts[0];
            int days = month_days[parts[1] - 1];
            if (parts[1] == 2 &&
                (year % 400 == 0 || (year % 4 == 0 && year % 100 != 0)))
                ++days;
            if (parts[2] <= days) {
                *value = (DataTime){parts[0], parts[1], parts[2], parts[3], parts[4]};
                return 1;
            }
        }
        puts("时间无效，请输入真实日期，例如：2027 6 15 10 30。");
    }
    return 0;
}

static int system_ready(const FlightSystem *system)
{
    if (system != NULL && system->flights != NULL)
        return 1;
    puts("航班系统未初始化。");
    return 0;
}

static void show_all_flights(FlightSystem *system)
{
    Flight *flight;
    int count = 0;
    list_for_each_entry(flight, &system->flights->list, list) {
        displayFlight(flight);
        ++count;
    }
    printf("共 %d 条航班信息。\n", count);
}

void flight_query_menu(FlightSystem *system)
{
    if (!system_ready(system))
        return;
    int choice;
    while (!feof(stdin) && !ferror(stdin)) {
        puts("\n====== 航班查询 ======\n"
             "1. 按航班号查询\n2. 按出发地查询\n3. 按目的地查询\n"
             "4. 按票价查询（上下浮动 10%）\n5. 按出发时间查询\n"
             "7. 显示全部航班\n0. 返回上一级");
        if (!read_integer("请选择: ", 0, FLIGHT_ALL, &choice) || choice == 0)
            return;
        if (choice == FLIGHT_ALL) {
            show_all_flights(system);
            continue;
        }
        if (choice == FLIGHT_TOTAL) {
            puts("无效选项，请按菜单编号选择。");
            continue;
        }
        char text[CITY_CAP];
        float price = 0.0f;
        DataTime departure = {0};
        if (choice == FLIGHT_NUMBER_INFO) {
            if (!read_text("请输入航班号: ", text, FLIGHT_NUMBER_CAP))
                return;
        } else if (choice == FLIGHT_DEPARTURE || choice == FLIGHT_DESTINATION) {
            if (!read_text(choice == FLIGHT_DEPARTURE ? "请输入出发地: " :
                           "请输入目的地: ", text, sizeof text))
                return;
        } else if (choice == FLIGHT_PRICE) {
            if (!read_price("请输入参考票价: ", &price))
                return;
        } else if (!read_datetime(&departure)) {
            return;
        }
        Flight *flight;
        int matches = 0;
        list_for_each_entry(flight, &system->flights->list, list) {
            int matched = 0;
            switch (choice) {
            case FLIGHT_NUMBER_INFO:
                matched = strcmp(flight->flight_number, text) == 0;
                break;
            case FLIGHT_DEPARTURE:
                matched = strcmp(flight->departureCity, text) == 0;
                break;
            case FLIGHT_DESTINATION:
                matched = strcmp(flight->destination, text) == 0;
                break;
            case FLIGHT_PRICE:
                matched = flight->price >= (double)price * 0.9 &&
                          flight->price <= (double)price * 1.1;
                break;
            case FLIGHT_TIME:
                matched = flight->departure_time.year == departure.year &&
                          flight->departure_time.month == departure.month &&
                          flight->departure_time.day == departure.day &&
                          flight->departure_time.hour == departure.hour &&
                          flight->departure_time.minute == departure.minute;
                break;
            }
            if (matched) {
                displayFlight(flight);
                ++matches;
            }
        }
        if (matches == 0)
            puts("未找到符合条件的航班。");
        else
            printf("共找到 %d 条航班。\n", matches);
    }
}

void user_register_menu(User *users_head)
{
    if (users_head == NULL)
        return;
    char username[USERNAME_CAP], password[PASSWORD_CAP], confirmation[PASSWORD_CAP];
    puts("\n====== 用户注册 ======");
    if (!read_text("请输入用户名: ", username, sizeof username) ||
        !read_text("请输入密码: ", password, sizeof password) ||
        !read_text("请再次输入密码: ", confirmation, sizeof confirmation))
        return;
    if (strcmp(password, confirmation) != 0) {
        puts("两次密码不一致，注册未完成。");
        return;
    }
    user_register(users_head, username, password);
}

void user_menu(FlightSystem *system, User *current_user)
{
    if (!system_ready(system) || current_user == NULL)
        return;
    int choice;
    while (!feof(stdin) && !ferror(stdin)) {
        printf("\n====== 用户菜单：%s ======\n", current_user->userName);
        puts("1. 查询航班\n2. 预订航班\n3. 取消预订\n4. 查看我的订单\n0. 退出登录");
        if (!read_integer("请选择: ", 0, 4, &choice) || choice == 0)
            break;
        if (choice == 1) {
            flight_query_menu(system);
        } else if (choice == 4) {
            user_find_flight(system, current_user);
        } else {
            char number[FLIGHT_NUMBER_CAP];
            if (!read_text("请输入航班号: ", number, sizeof number))
                break;
            int success = choice == 2 ? user_subScribe(system, current_user, number) :
                                       user_del_subScribe(system, current_user, number);
            if (success)
                puts(choice == 2 ? "预订成功。" : "退订成功。");
        }
    }
    user_logOut(&current_user);
    puts("已退出用户登录。");
}

void user_login_menu(FlightSystem *system, User *users_head)
{
    if (!system_ready(system) || users_head == NULL)
        return;
    char username[USERNAME_CAP], password[PASSWORD_CAP];
    puts("\n====== 用户登录 ======");
    if (!read_text("请输入用户名: ", username, sizeof username) ||
        !read_text("请输入密码: ", password, sizeof password))
        return;
    User *current_user = user_logIn(users_head, username, password);
    if (current_user != NULL)
        user_menu(system, current_user);
}

/* 管理端交互在菜单层统一读入，避免和旧接口的 scanf/getchar 混用。 */
static void add_flight_menu(FlightSystem *system)
{
    char number[FLIGHT_NUMBER_CAP], departure[CITY_CAP], destination[CITY_CAP];
    float price;
    int seats;
    DataTime time;
    if (!read_text("请输入新航班号: ", number, sizeof number))
        return;
    if (findFlightByNumber(system, number) != NULL) {
        puts("航班号已存在，新增失败。");
        return;
    }
    if (!read_text("请输入出发地: ", departure, sizeof departure) ||
        !read_text("请输入目的地: ", destination, sizeof destination))
        return;
    if (strcmp(departure, destination) == 0) {
        puts("出发地和目的地不能相同。");
        return;
    }
    if (!read_price("请输入票价: ", &price) ||
        !read_integer("请输入座位总量: ", 1, INT_MAX, &seats) ||
        !read_datetime(&time))
        return;
    if (system->flight_count == INT_MAX) {
        puts("航班数量已达上限。");
        return;
    }
    Flight *flight = newFlight(number, destination, departure, price, seats, time);
    if (flight == NULL)
        return;
    INIT_LIST_HEAD(&flight->list);
    list_add_tail(&flight->list, &system->flights->list);
    ++system->flight_count;
    puts("航班新增成功。");
    displayFlight(flight);
}

static void delete_flight_menu(FlightSystem *system, User *users_head)
{
    char number[FLIGHT_NUMBER_CAP];
    int confirm;
    if (!read_text("请输入要删除的航班号: ", number, sizeof number))
        return;
    Flight *flight = findFlightByNumber(system, number);
    if (flight == NULL) {
        puts("航班不存在。");
        return;
    }
    if (user_flight_is_referenced(users_head, number)) {
        puts("航班存在订单记录，不能删除；可将航班状态改为取消。");
        return;
    }
    displayFlight(flight);
    if (!read_integer("确认删除？1. 确认  0. 返回: ", 0, 1, &confirm) || !confirm)
        return;
    list_del(&flight->list);
    free(flight);
    --system->flight_count;
    puts("航班删除成功。");
}

static void edit_flight_menu(FlightSystem *system, User *users_head)
{
    char number[FLIGHT_NUMBER_CAP];
    int choice;
    if (!read_text("请输入要修改的航班号: ", number, sizeof number))
        return;
    Flight *flight = findFlightByNumber(system, number);
    if (flight == NULL) {
        puts("航班不存在。");
        return;
    }
    displayFlight(flight);
    puts("1. 修改航班号\n2. 修改出发地\n3. 修改目的地\n4. 修改票价\n"
         "5. 修改出发时间\n6. 修改状态（0 正常 / 1 延误 / 2 取消）\n0. 返回\n"
         "座位总量保持固定，余票由订票、退订自动维护。");
    if (!read_integer("请选择: ", 0, 6, &choice) || choice == 0)
        return;

    /* 先写入副本，输入全部通过后才提交，EOF 不会留下半次修改。 */
    Flight updated = *flight;
    switch (choice) {
    case 1: {
        if (user_flight_is_referenced(users_head, number)) {
            puts("航班存在订单记录，不能修改航班号。");
            return;
        }
        if (!read_text("请输入新航班号: ", updated.flight_number,
                       sizeof updated.flight_number))
            return;
        Flight *existing = findFlightByNumber(system, updated.flight_number);
        if (existing != NULL && existing != flight) {
            puts("航班号已被使用，修改失败。");
            return;
        }
        break;
    }
    case 2:
        if (!read_text("请输入新出发地: ", updated.departureCity,
                       sizeof updated.departureCity))
            return;
        break;
    case 3:
        if (!read_text("请输入新目的地: ", updated.destination,
                       sizeof updated.destination))
            return;
        break;
    case 4:
        if (!read_price("请输入新票价: ", &updated.price))
            return;
        break;
    case 5:
        if (!read_datetime(&updated.departure_time))
            return;
        break;
    case 6:
        if (!read_integer("请输入新状态（0/1/2）: ", 0, 2, &updated.flight_status))
            return;
        break;
    }
    if (strcmp(updated.departureCity, updated.destination) == 0) {
        puts("出发地和目的地不能相同，修改失败。");
        return;
    }
    *flight = updated;
    puts("航班修改成功。");
    displayFlight(flight);
}

static void admin_menu(FlightSystem *system, User *users_head)
{
    int choice;
    while (!feof(stdin) && !ferror(stdin)) {
        puts("\n====== 管理员菜单 ======\n1. 查询航班\n2. 新增航班\n"
             "3. 修改航班\n4. 删除航班\n0. 退出管理员登录");
        if (!read_integer("请选择: ", 0, 4, &choice) || choice == 0)
            return;
        switch (choice) {
        case 1: flight_query_menu(system); break;
        case 2: add_flight_menu(system); break;
        case 3: edit_flight_menu(system, users_head); break;
        case 4: delete_flight_menu(system, users_head); break;
        }
    }
}

void admin_login_menu(FlightSystem *system, User *users_head)
{
    if (!system_ready(system) || users_head == NULL)
        return;
    char username[USERNAME_CAP], password[PASSWORD_CAP];
    puts("\n====== 管理员登录 ======");
    if (!read_text("请输入管理员账号: ", username, sizeof username) ||
        !read_text("请输入管理员密码: ", password, sizeof password))
        return;
    if (strcmp(username, MENU_ADMIN_USERNAME) != 0 ||
        strcmp(password, MENU_ADMIN_PASSWORD) != 0) {
        puts("管理员账号或密码错误。");
        return;
    }
    puts("管理员登录成功。");
    admin_menu(system, users_head);
    puts("已退出管理员登录。");
}

void main_menu(FlightSystem *system)
{
    if (!system_ready(system))
        return;
    User users_head;
    user_list_init(&users_head);
    int choice;
    puts("提示：当前数据仅保存在内存中，退出程序后不会保留。");
    while (!feof(stdin) && !ferror(stdin)) {
        puts("\n====== 航班管理系统 ======\n1. 用户登录\n2. 用户注册\n"
             "3. 管理员登录\n4. 退出系统\n5. 查询航班");
        if (!read_integer("请选择: ", 1, 5, &choice) || choice == 4)
            break;
        switch (choice) {
        case 1: user_login_menu(system, &users_head); break;
        case 2: user_register_menu(&users_head); break;
        case 3: admin_login_menu(system, &users_head); break;
        case 5: flight_query_menu(system); break;
        }
    }
    user_list_destroy(&users_head, NULL);
    puts("已退出航班管理系统。");
}
