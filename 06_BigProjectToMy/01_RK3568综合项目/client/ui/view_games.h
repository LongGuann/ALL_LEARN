/**
 * @file    view_games.h
 * @brief   游戏中心视图模块对外接口声明
 * @details 提供游戏大厅与 2048、贪吃蛇、单机/联网五子棋子页面的创建、联机信令分发及离页控制接口。
 */

#ifndef __VIEW_GAMES_H__
#define __VIEW_GAMES_H__

#include <stdbool.h>
#include "lvgl.h"
#include "ui_manager.h"

/**
 * @brief 游戏中心对外业务回调集合
 */
typedef struct {
    void (*on_game_send)(const char *action, const char *to_account, int x, int y, int stone); /* on_game_send: 发送五子棋联机信令回调，参数依次为动作名、目标账号、落子列/行坐标与棋子颜色 */
    void (*on_switch_to_games_tab)(void);                                                      /* on_switch_to_games_tab: 请求主框架切换至游戏中心标签页的回调 */
} view_games_callbacks_t;

/**
 * @brief  创建游戏中心主视图（含大厅、2048、贪吃蛇及五子棋子面板）
 * @param  parent  父容器 LVGL 对象
 * @param  cbs     外部业务回调表指针，可为 NULL
 * @return 创建成功的游戏中心根节点 LVGL 对象
 */
lv_obj_t *view_games_create(lv_obj_t *parent, const view_games_callbacks_t *cbs);

/**
 * @brief  从聊天室或私聊入口发起联网五子棋对战邀请
 * @param  target_account  目标用户账号，为空时默认向公共大厅发送邀战
 * @param  target_name     目标用户显示昵称，为空时回退使用 target_account
 */
void view_games_start_online_invite(const char *target_account, const char *target_name);

/**
 * @brief  处理服务端转发的五子棋联机信令事件
 * @param  ev  统一 UI 事件结构指针（ev->channel 区分 invite / accept / move / restart）
 */
void view_games_on_net_event(const ui_event_t *ev);

/**
 * @brief  离开游戏中心视图时的清理钩子，自动暂停贪吃蛇驱动定时器
 */
void view_games_on_leave(void);

#endif /* __VIEW_GAMES_H__ */
