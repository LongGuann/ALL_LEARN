/**
 * @file    view_lyrics.h
 * @brief   Apple Music 风格全屏沉浸式音乐歌词视图接口声明
 * @details 挂载于 lv_layer_top() 的 1024x600 全屏歌词浮层：
 *          左侧展示专辑封面（支持同名 JPG/PNG/BMP 封面解码或程序化封面）、歌名/歌手/专辑、
 *          进度条、播放控制排及系统音量滑条；右侧基于 C 语言正则解析的 LRC 歌词实现
 *          逐句高亮放大、远近渐隐与平滑居中滚动，背景自动提取封面主色模糊晕染。
 */

#ifndef __VIEW_LYRICS_H__
#define __VIEW_LYRICS_H__

#include <stdbool.h>
#include "media/media_player.h"

/**
 * @brief 全屏歌词视图向音乐播放器主控模块派发的交互回调集合
 */
typedef struct {
    void (*on_play_pause)(void);     /* on_play_pause: 点击播放/暂停主控按钮 */
    void (*on_prev)(void);           /* on_prev: 点击上一首按钮 */
    void (*on_next)(void);           /* on_next: 点击下一首按钮 */
    void (*on_toggle_loop)(void);    /* on_toggle_loop: 点击循环模式按钮 */
    void (*on_toggle_shuffle)(void); /* on_toggle_shuffle: 点击随机播放按钮 */
} view_lyrics_callbacks_t;

/**
 * @brief  初始化全屏歌词浮层及 120ms 高精度歌词同步定时器（幂等调用）
 * @param  cbs  播放控制回调表指针
 */
void view_lyrics_init(const view_lyrics_callbacks_t *cbs);

/**
 * @brief  绑定并加载指定曲目的音频元信息、封面图片与同名 LRC 歌词（通过 C 正则解析）
 * @param  item       当前曲目信息指针
 * @param  track_idx  当前曲目在列表中的索引（用于程序化封面/背景氛围配色）
 */
void view_lyrics_load_track(const media_item_t *item, int track_idx);

/**
 * @brief  显示 1024x600 全屏歌词界面并立即同步当前播放进度与高亮行
 */
void view_lyrics_show(void);

/**
 * @brief  以平滑下滑淡出动画隐藏全屏歌词界面（不中断当前后台音乐播放）
 */
void view_lyrics_hide(void);

/**
 * @brief  立即无动画隐藏全屏歌词界面（用于切换至全屏视频或退出登录避免浮层重叠）
 */
void view_lyrics_hide_immediate(void);

/**
 * @brief  查询全屏歌词界面当前是否处于可见状态
 * @return true 可见，false 隐藏
 */
bool view_lyrics_is_visible(void);

/**
 * @brief  同步刷新播放态、循环态及随机态按钮视觉外观
 * @param  state    当前音频播放状态
 * @param  loop     列表循环开关
 * @param  shuffle  随机播放开关
 */
void view_lyrics_sync_controls(media_state_t state, bool loop, bool shuffle);

/**
 * @brief  获取当前播放时刻对应的实时歌词文本（供普通音乐页底部单行预览复用）
 * @return 当前激活歌词只读字符串；前奏期或无歌词时返回空字符串 ""
 */
const char *view_lyrics_get_current_line(void);

/**
 * @brief  查询当前曲目是否成功加载并解析到有效 LRC 歌词
 * @return true 存在有效歌词行，false 无歌词
 */
bool view_lyrics_has_lrc(void);

#endif /* __VIEW_LYRICS_H__ */
