/**
 * @file    media_player.h
 * @brief   基于 Linux 多进程的本地音视频播放控制接口声明
 * @details 通过 fork/execvp 拉起独立播放子进程（aplay/mpg123/madplay/mplayer/gst-play-1.0），
 *          使用 SIGSTOP/SIGCONT/SIGTERM 信号控制暂停与终止，并通过 waitpid 及时回收子进程。
 */

#ifndef __MEDIA_PLAYER_H__
#define __MEDIA_PLAYER_H__

#include <stdbool.h>
#include <stdint.h>

/* 单次媒体目录扫描支持的最大条目数 */
#define MEDIA_MAX_FILES 32

/**
 * @brief  本地媒体文件条目描述结构体
 */
typedef struct {
    char name[96];       /* name: 去除扩展名后的展示名称 */
    char filename[128];  /* filename: 含扩展名的原始文件名 */
    char path[256];      /* path: 相对或绝对文件路径 */
    int  duration_sec;   /* duration_sec: 媒体估算或解析总时长（单位：秒） */
} media_item_t;

/**
 * @brief  音视频播放器运行状态枚举
 */
typedef enum {
    MEDIA_STATE_STOPPED = 0, /* MEDIA_STATE_STOPPED: 已停止或播放结束 */
    MEDIA_STATE_PLAYING = 1, /* MEDIA_STATE_PLAYING: 正在播放中 */
    MEDIA_STATE_PAUSED  = 2  /* MEDIA_STATE_PAUSED: 已发送 SIGSTOP 挂起暂停 */
} media_state_t;

/**
 * @brief  初始化本地媒体目录结构，并在需要时生成内置示范 WAV 音频文件
 */
void media_init(void);

/**
 * @brief  扫描 assets/music 目录下的受支持音频文件列表
 * @param  out        调用方提供的媒体条目输出数组
 * @param  max_count  输出数组最大容量
 * @return 实际扫描到的音频文件数量
 */
int media_scan_music(media_item_t *out, int max_count);

/**
 * @brief  扫描 assets/video 目录下的受支持视频文件列表
 * @param  out        调用方提供的媒体条目输出数组
 * @param  max_count  输出数组最大容量
 * @return 实际扫描到的视频文件数量
 */
int media_scan_video(media_item_t *out, int max_count);

/**
 * @brief  启动后台子进程播放指定音频文件（若已有音频播放中则先停止）
 * @param  path  目标音频文件路径
 * @return 0 启动成功，-1 文件不可读或无可用播放器
 */
int           media_music_play(const char *path);

/**
 * @brief  切换当前音频播放进程的暂停/恢复状态
 */
void          media_music_toggle_pause(void);

/**
 * @brief  停止当前音频播放进程并回收子进程资源
 */
void          media_music_stop(void);

/**
 * @brief  查询音频播放器当前状态（内部会非阻塞回收已退出子进程）
 * @return 当前音频播放状态枚举值
 */
media_state_t media_music_get_state(void);

/**
 * @brief  获取当前音频已播放的有效时长（已扣除暂停累计时长）
 * @return 已播放时长（单位：秒），停止状态返回 0
 */
int           media_music_get_elapsed_sec(void);

/**
 * @brief  获取当前音频已播放的高精度有效时长（单调时钟，已扣除暂停累计时长，用于歌词同步）
 * @return 已播放时长（单位：毫秒），停止状态返回 0
 */
int           media_music_get_elapsed_ms(void);

/**
 * @brief  设置系统音频输出音量百分比（0~100），若系统存在 amixer 则异步下发 ALSA 混音器
 * @param  percent  目标音量百分比（自动钳位至 0~100）
 */
void          media_set_volume(int percent);

/**
 * @brief  获取当前记录的系统音频输出音量百分比（0~100）
 * @return 音量百分比
 */
int           media_get_volume(void);

/**
 * @brief  启动后台子进程播放指定视频文件（启动前会自动停止背景音乐避免混音）
 * @param  path  目标视频文件路径
 * @param  x     目标视口左上角 X 坐标（保留参数）
 * @param  y     目标视口左上角 Y 坐标（保留参数）
 * @param  w     目标视频渲染宽度（单位：像素，RK3568 fbdev2 模式下用于缩放对齐）
 * @param  h     目标视频渲染高度（单位：像素，RK3568 fbdev2 模式下用于缩放对齐）
 * @return 0 启动成功，-1 文件不可读或无可用视频播放器
 */
int           media_video_play(const char *path, int x, int y, int w, int h);

/**
 * @brief  切换当前视频播放进程的暂停/恢复状态
 */
void          media_video_toggle_pause(void);

/**
 * @brief  停止当前视频播放进程并回收子进程资源
 */
void          media_video_stop(void);

/**
 * @brief  查询视频播放器当前状态（内部会非阻塞回收已退出子进程）
 * @return 当前视频播放状态枚举值
 */
media_state_t media_video_get_state(void);

/**
 * @brief  获取当前视频已播放的有效时长（已扣除暂停累计时长）
 * @return 已播放时长（单位：秒），停止状态返回 0
 */
int           media_video_get_elapsed_sec(void);

/**
 * @brief  强制停止并回收所有音频与视频子进程，用于退出登录或程序关闭时清理资源
 */
void media_shutdown(void);

#endif /* __MEDIA_PLAYER_H__ */
