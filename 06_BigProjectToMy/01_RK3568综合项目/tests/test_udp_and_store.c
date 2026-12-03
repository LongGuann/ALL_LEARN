#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "hal/hal_hw.h"
#include "log.h"
#include "net/udp_peer.h"
#include "storage/chat_store.h"
#include "ui/ui_manager.h"

int main(void)
{
    log_init(LOG_LEVEL_DEBUG, NULL);
    LOG_I("====== Phase 5 UDP P2P + ChatStore + HAL_HW 联合测试开始 ======");

    /* 1. 测试 UDP P2P 环回自收发 + 跨线程 ui_post_event 投递 */
    assert(udp_peer_start(19100) == 0);
    uint16_t port = udp_peer_get_port();
    assert(port >= 19100);

    assert(udp_peer_send_msg("127.0.0.1", port, "alice", "爱丽丝", "你好，这是一条 UDP P2P 私聊！") == 0);

    ui_event_t ev;
    bool got = false;
    for (int i = 0; i < 30; i++) {
        if (ui_pop_event(&ev)) {
            got = true;
            break;
        }
        usleep(50 * 1000);
    }
    assert(got);
    assert(ev.type == UI_EVT_CHAT_MSG);
    assert(strcmp(ev.from, "alice") == 0);
    assert(strcmp(ev.nickname, "爱丽丝") == 0);
    assert(strcmp(ev.text, "你好，这是一条 UDP P2P 私聊！") == 0);
    udp_peer_stop();
    LOG_I("[PASS] 1. UDP P2P 直连收发与 UI 跨线程事件投递通过");

    /* 2. 测试本地聊天记录持久化 (写入 35 条 -> 精准加载最近 20 条) */
    unlink("logs/chat_ut_user_bob.dat");
    for (int i = 1; i <= 35; i++) {
        char msg[64];
        snprintf(msg, sizeof(msg), "历史消息 #%d", i);
        assert(chat_store_append("ut_user", "bob", (i % 2 == 0) ? "我" : "鲍勃",
                                 msg, (i % 2 == 0)) == 0);
    }

    chat_record_t recent[20];
    int cnt = chat_store_load_recent("ut_user", "bob", recent, 20);
    assert(cnt == 20);
    assert(strcmp(recent[0].content, "历史消息 #16") == 0);
    assert(strcmp(recent[19].content, "历史消息 #35") == 0);
    unlink("logs/chat_ut_user_bob.dat");
    LOG_I("[PASS] 2. ChatStore 文件 IO 落盘与最近 20 条精准加载通过");

    /* 3. 测试硬件温度采集与消息提醒（PC 仿真安全降级） */
    hal_hw_init();
    double temp = hal_hw_read_soc_temp();
    assert(temp > 1.0 && temp < 120.0);
    hal_hw_notify_new_message();
    LOG_I("[PASS] 3. HAL_HW 温度读取 (%.1f℃) 与消息提醒通过", temp);

    LOG_I("====== 恭喜！Phase 5 联合测试全部通过！ ======");
    log_close();
    return 0;
}
