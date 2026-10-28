# 用户模块设计参考

本目录是一套独立的学习参考，保留原来的 `src/user.c`、`inc/user.h` 和菜单。
沿用现有 User、UserSubscribe 和 FlightSystem 字段，复用项目的 `src/flight.c`。
根目录 Makefile 只编译 `src/*.c`，不会把这里的参考函数一起编进主程序。

## 文件和阅读顺序

1. `user.h`：看接口、参数和订单状态。
2. `user.c`：先看退出/注销，再看订票/退订，最后看查询和清理。
3. `example_main.c`：完整调用流程，没有终端输入。
4. `tests.c`：边界场景、库存一致性及内存分配失败测试。

## 运行

在本目录执行：

```bash
make run
make test
make asan
```

默认使用 GCC、GNU11 和现有内核链表，警告按错误处理。测试中的分配包装使用 GNU 链接器。
运行时将本地时区设为 Asia/Singapore。示例使用 2099 年的航班，避免样例很快过期。

在不支持 LeakSanitizer 的调试环境里，可以运行：

```bash
ASAN_OPTIONS=detect_leaks=0 make asan
```

此时仍执行地址/未定义行为检查；测试还单独统计项目代码分配/释放的内存块，并检查最终为零。

## 固定规则

- 用户头节点初始化一次，由调用者持有。登录返回链表中实际用户的借用指针。
- 业务操作成功返回 1，失败返回 0；登录成功返回 User*，失败返回 NULL。
- 菜单读取输入，业务函数不调用 scanf/fgets/getchar，不等待按键。
- 一位用户对同一航班最多保留一条有效预订；每次重新订票新增历史记录。
- 预订状态：0 已预订，1 已使用，2 已取消。预订创建失败不能先扣余票。
- 正常或延误且计划出发时间在未来的航班可以预订；取消、已过计划出发时间、非法日期、满员均拒绝。
- 退订仅处理当前用户的有效预订；重复退订不会再次增加余票。退订依预订状态判断，未增加起飞后退订时间政策。
- 当前版本不自动把历史预订转换为“已使用”，该状态留给后续使用/核销功能。
- 存在有效预订或异常状态的记录时拒绝注销。成功注销会释放该用户所有历史记录并清除当前登录指针。
- 查询展示个人订单及状态，再查关联航班；航班缺失时保留订单并提示异常。
- 初始化后的链表必须完整有效；传入 current_user 必须来自登录，不能传用户头节点。
- 为单进程、单登录会话设计，注销后其他位置不应保留该用户的别名指针。
- 保留现有密码数组模型，数据仅在内存中；不包含文件保存、支付或退款功能。

## 为什么不再保留两套订票逻辑

| 模块 | 职责 |
|---|---|
| flight.c | 航班创建、查找、公共信息显示 |
| user.c | 账号、登录会话操作、个人订单及库存同步 |
| admin.c | 航班新增和修改；删除/改号前检查用户订单引用 |
| menu.c | 输入、菜单循环、确认注销、调用业务函数 |

将参考代码迁入主项目时：

1. 对照合并本目录 user.h 到 inc/user.h，合并 user.c 到 src/user.c；同步修改所有调用处。
2. 删除 flight.c 中旧的 user_flight_subscribe、user_flight_cancel、user_flight_view 及其头文件声明；新菜单统一调用用户模块。
3. 公共航班查询继续使用 findFlightByNumber 等；displayFlightInfoUser 的交互循环后续移入 menu.c。
4. 用户菜单接收航班系统和当前用户；需要退出、注销时，持有会话的调用者传入 &current_user。
5. 管理员删除或修改航班号前，使用下面的检查。已取消、已使用的历史记录也需要保持关联。

```c
if (user_flight_is_referenced(&users_head, flight_number)) {
    printf("该航班有订单记录，不能删除或修改编号。\n");
    return;
}
```

6. 退出整个程序时先 user_list_destroy(&users_head, &current_user)，再释放航班及航班系统。
   user_list_destroy 是进程退出清理，不是运行中的账号注销；它不为有效预订逐一恢复库存。
7. 迁移时不要同时编译原 user.c 和参考 user.c，避免函数重复定义。

## 菜单调用方式

```c
/* users_head、system 已初始化，current_user 由登录结果保存。 */
current_user = user_logIn(&users_head, username, password);

if (current_user != NULL) {
    int ok = user_subScribe(&system, current_user, flight_number);
    printf("%s\n", ok ? "预订成功" : "预订失败");
    user_find_flight(&system, current_user);

    ok = user_del_subScribe(&system, current_user, flight_number);
    printf("%s\n", ok ? "退订成功" : "退订失败");
}

/* 退出登录：不释放账号和订单。 */
user_logOut(&current_user);

/* 注销：重新登录，菜单确认并读取密码后再调用。 */
current_user = user_logIn(&users_head, username, password);
int deleted = user_del(&users_head, &current_user, password);
printf("%s\n", deleted ? "账号已注销" : "账号保留");
```

业务函数不会检查“菜单是否已经让用户确认”，确认交互是菜单的职责。
其他用户仍可预订同一航班，但不能通过自己的用户指针退掉别人的订单。
