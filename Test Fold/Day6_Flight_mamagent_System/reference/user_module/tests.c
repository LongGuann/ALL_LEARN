#include "user.h"
#include <assert.h>

#ifdef NDEBUG
#error "这些检查需要启用 assert，请移除 -DNDEBUG"
#endif

/* GNU 链接器的分配包装：测试失败路径，并统计本次测试中的项目分配。 */
void *__real_malloc(size_t size);
void __real_free(void *pointer);
void *__wrap_malloc(size_t size);
void __wrap_free(void *pointer);

static size_t live_allocations;
static int fail_next_allocation;

void *__wrap_malloc(size_t size)
{
    if (fail_next_allocation) {
        fail_next_allocation = 0;
        return NULL;
    }
    void *pointer = __real_malloc(size);
    if (pointer != NULL)
        live_allocations++;
    return pointer;
}

void __wrap_free(void *pointer)
{
    if (pointer != NULL) {
        assert(live_allocations > 0);
        live_allocations--;
    }
    __real_free(pointer);
}

static int order_count(User *user)
{
    return list_count_nodes(&user->subcribe_list);
}

static UserSubscribe *first_order(User *user)
{
    assert(!list_empty(&user->subcribe_list));
    return list_first_entry(&user->subcribe_list, UserSubscribe, list);
}

static void test_registration(void)
{
    User head = {0};
    user_list_init(&head);
    User *current = NULL;
    assert(user_logIn(&head, "alice", "pw-a") == NULL);
    assert(user_register(&head, "alice", "pw-a") == 1);
    assert(user_register(&head, "alice", "pw-b") == 0);
    assert(user_register(&head, "bob", "pw-b") == 1);
    assert(list_count_nodes(&head.list) == 2);
    assert(user_register(NULL, "x", "pw") == 0);
    assert(user_register(&head, NULL, "pw") == 0);
    assert(user_register(&head, "", "pw") == 0);
    assert(user_register(&head, "x", "") == 0);

    size_t before = live_allocations;
    assert(create_user_node(NULL, "pw") == NULL);
    assert(create_subscribe(NULL) == NULL);
    assert(live_allocations == before);

    char name[USERNAME_CAP + 1];
    memset(name, 'n', USERNAME_CAP);
    name[USERNAME_CAP] = '\0';
    assert(user_register(&head, name, "pw") == 0);
    name[USERNAME_CAP - 1] = '\0';
    assert(user_register(&head, name, "pw") == 1);
    char password[PASSWORD_CAP + 1];
    memset(password, 'p', PASSWORD_CAP);
    password[PASSWORD_CAP] = '\0';
    assert(user_register(&head, "long-password", password) == 0);
    password[PASSWORD_CAP - 1] = '\0';
    assert(user_register(&head, "max-password", password) == 1);

    int count = list_count_nodes(&head.list);
    before = live_allocations;
    fail_next_allocation = 1;
    assert(user_register(&head, "allocation-failure", "pw") == 0);
    assert(fail_next_allocation == 0);
    assert(list_count_nodes(&head.list) == count);
    assert(live_allocations == before);

    assert(user_logIn(NULL, "alice", "pw-a") == NULL);
    assert(user_logIn(&head, NULL, "pw-a") == NULL);
    assert(user_logIn(&head, "alice", "wrong") == NULL);
    assert(user_logIn(&head, "alice", "pw-b") == NULL);
    current = user_logIn(&head, "alice", "pw-a");
    assert(current != NULL && strcmp(current->userName, "alice") == 0);
    assert(user_logOut(&current) == 1 && current == NULL);
    assert(user_logOut(&current) == 0);
    assert(user_logOut(NULL) == 0);
    assert(list_count_nodes(&head.list) == count);
    current = user_logIn(&head, "alice", "pw-a");
    assert(current != NULL);
    assert(user_del(&head, &current, "wrong") == 0 && current != NULL);

    User foreign = {0};
    user_list_init(&foreign);
    User *invalid = &foreign;
    assert(user_del(&head, &invalid, "pw-a") == 0);
    invalid = &head;
    assert(user_del(&head, &invalid, "pw-a") == 0);

    user_list_destroy(&head, &current);
    assert(current == NULL && list_empty(&head.list));
    user_list_destroy(&head, &current);
    assert(live_allocations == 0);
}

static void test_booking_and_deletion(void)
{
    User head = {0};
    user_list_init(&head);
    assert(user_register(&head, "alice", "pw-a") == 1);
    assert(user_register(&head, "bob", "pw-b") == 1);
    assert(user_register(&head, "charlie", "pw-c") == 1);
    User *alice = user_logIn(&head, "alice", "pw-a");
    User *bob = user_logIn(&head, "bob", "pw-b");
    User *charlie = user_logIn(&head, "charlie", "pw-c");

    Flight sentinel = {0};
    INIT_LIST_HEAD(&sentinel.list);
    FlightSystem system = {&sentinel, 0};
    DataTime future = {2099, 11, 1, 10, 30};
    Flight *flight = newFlight("CA123", "Beijing", "Shanghai", 500.0f, 2, future);
    assert(flight != NULL);
    list_add_tail(&flight->list, &sentinel.list);
    system.flight_count++;

    assert(user_subScribe(&system, NULL, "CA123") == 0);
    assert(user_subScribe(NULL, alice, "CA123") == 0);
    assert(user_subScribe(&system, alice, NULL) == 0);
    assert(user_subScribe(&system, alice, "MISSING") == 0);
    assert(flight->remaining_seats == 2 && order_count(alice) == 0);

    flight->flight_status = 2;
    assert(user_subScribe(&system, alice, "CA123") == 0);
    flight->flight_status = 99;
    assert(user_subScribe(&system, alice, "CA123") == 0);
    flight->flight_status = 0;
    flight->departure_time.year = 2020;
    assert(user_subScribe(&system, alice, "CA123") == 0);
    flight->departure_time = (DataTime){2099, 2, 30, 10, 30};
    assert(user_subScribe(&system, alice, "CA123") == 0);
    flight->departure_time = future;
    flight->remaining_seats = 3;
    assert(user_subScribe(&system, alice, "CA123") == 0);
    flight->remaining_seats = 2;

    assert(user_subScribe(&system, alice, "CA123") == 1);
    assert(flight->remaining_seats == 1 && order_count(alice) == 1);
    assert(user_subScribe(&system, alice, "CA123") == 0);
    assert(flight->remaining_seats == 1 && order_count(alice) == 1);
    assert(order_count(bob) == 0);
    user_find_flight(&system, bob);
    assert(user_del_subScribe(&system, bob, "CA123") == 0);
    assert(flight->remaining_seats == 1);

    flight->flight_status = 1; /* 延误但计划出发时间在未来，仍允许预订。 */
    assert(user_subScribe(&system, bob, "CA123") == 1);
    assert(flight->remaining_seats == 0);
    assert(user_subScribe(&system, charlie, "CA123") == 0);
    assert(order_count(charlie) == 0);
    assert(user_del(&head, &alice, "pw-a") == 0 && alice != NULL);

    /* 模拟航班被错误删除：查询仍显示订单，退订不擅自改变订单。 */
    list_del(&flight->list);
    user_find_flight(&system, alice);
    assert(user_del_subScribe(&system, alice, "CA123") == 0);
    assert(first_order(alice)->status == SUB_BOOKED);
    assert(flight->remaining_seats == 0);
    list_add_tail(&flight->list, &sentinel.list);

    assert(user_del_subScribe(&system, alice, "CA123") == 1);
    assert(flight->remaining_seats == 1);
    assert(first_order(alice)->status == SUB_CANCELLED);
    assert(user_del_subScribe(&system, alice, "CA123") == 0);
    assert(flight->remaining_seats == 1);

    size_t before = live_allocations;
    fail_next_allocation = 1;
    assert(user_subScribe(&system, alice, "CA123") == 0);
    assert(fail_next_allocation == 0);
    assert(flight->remaining_seats == 1 && order_count(alice) == 1);
    assert(live_allocations == before);
    assert(user_subScribe(&system, alice, "CA123") == 1);
    assert(flight->remaining_seats == 0 && order_count(alice) == 2);
    assert(user_del_subScribe(&system, alice, "CA123") == 1);
    assert(user_del_subScribe(&system, bob, "CA123") == 1);
    assert(flight->remaining_seats == flight->total_seats);
    user_find_flight(&system, alice);

    /* 已取消记录同样引用航班，管理员不能物理删除或改号。 */
    assert(user_flight_is_referenced(&head, "CA123") == 1);
    assert(user_del(&head, &alice, "pw-a") == 1 && alice == NULL);
    assert(user_logIn(&head, "alice", "pw-a") == NULL);
    assert(user_flight_is_referenced(&head, "CA123") == 1);
    assert(user_del(&head, &bob, "pw-b") == 1 && bob == NULL);
    assert(user_flight_is_referenced(&head, "CA123") == 0);

    /* 已使用历史可以随账号删除；不会恢复座位。 */
    UserSubscribe *used = create_subscribe("CA123");
    assert(used != NULL);
    used->status = SUB_USED;
    list_add_tail(&used->list, &charlie->subcribe_list);
    assert(user_del(&head, &charlie, "pw-c") == 1 && charlie == NULL);
    assert(flight->remaining_seats == 2);

    user_list_destroy(&head, &alice);
    list_del(&flight->list);
    free(flight);
    assert(live_allocations == 0);
}

int main(void)
{
    test_registration();
    puts("[通过] 注册、登录、退出、参数边界和创建失败。");
    test_booking_and_deletion();
    puts("[通过] 订票、退订、隔离、历史、注销和关联数据保护。");
    puts("全部检查通过，项目分配的存活内存块数为 0。");
    return 0;
}
