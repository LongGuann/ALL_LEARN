/**
 * @file    view_media.h
 * @brief   本地音视频播放视图模块对外接口声明
 * @details 封装本地音乐播放页与全屏影院视频页的界面构建、周期进度同步及离页防占屏回收接口。
 */

#ifndef __VIEW_MEDIA_H__
#define __VIEW_MEDIA_H__

#include "lvgl.h"

/**
 * @brief  创建本地音乐播放视图并绑定后端音频播放模块
 * @param  parent  父容器 LVGL 对象
 * @return 创建成功的音乐视图根节点 LVGL 对象
 */
lv_obj_t *view_music_create(lv_obj_t *parent);

/**
 * @brief  创建本地视频视图及顶层全屏影院浮层
 * @param  parent  父容器 LVGL 对象
 * @return 创建成功的视频视图根节点 LVGL 对象
 */
lv_obj_t *view_video_create(lv_obj_t *parent);

/**
 * @brief  周期性刷新音乐与全屏视频的播放进度条、已播时长及播完状态
 */
void view_media_tick(void);

/**
 * @brief  切离视频页面时的清理钩子，立即退出全屏并停止播放进程以避免继续写入 fbdev
 */
void view_video_on_leave(void);

/**
 * @brief  隐藏可能处于打开状态的全屏音乐歌词浮层（用于登出或切换至全屏视频时）
 */
void view_music_hide_lyrics(void);

#endif /* __VIEW_MEDIA_H__ */
