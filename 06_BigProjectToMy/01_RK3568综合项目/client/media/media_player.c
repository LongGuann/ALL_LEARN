/**
 * @file    media_player.c
 * @brief   多进程本地音视频播放引擎实现
 * @details 管理音频与视频两个独立子进程句柄，负责目录扫描、示范 WAV 合成、
 *          平台差异化播放器选择（含 RK3568 MPlayer fbdev2 居中视口适配）及子进程信号控制。
 */

#include "media_player.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "log.h"
#include "lrc_parser.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/**
 * @brief  获取系统单调时钟当前毫秒数（不受系统时间跳变影响）
 * @return 单调递增毫秒时间戳
 */
static int64_t monotonic_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + (int64_t)(ts.tv_nsec / 1000000);
}

/**
 * @brief  单个外部播放器子进程的运行态与计时上下文
 */
typedef struct {
    pid_t         pid;             /* pid: 子进程 PID，无活动进程时为 -1 */
    media_state_t state;           /* state: 当前播放状态（停止/播放/暂停） */
    int64_t       start_ms;        /* start_ms: 本次播放启动时的单调毫秒时间戳 */
    int64_t       pause_ms;        /* pause_ms: 最近一次进入暂停状态的单调毫秒时间戳 */
    int64_t       paused_accum_ms; /* paused_accum_ms: 本次播放周期累计暂停总毫秒数 */
} player_proc_t;

/* 音频与视频后台子进程控制块及音量缓存 */
static player_proc_t g_music_proc = { .pid = -1, .state = MEDIA_STATE_STOPPED }; /* g_music_proc: 当前音频播放子进程上下文 */
static player_proc_t g_video_proc = { .pid = -1, .state = MEDIA_STATE_STOPPED }; /* g_video_proc: 当前视频播放子进程上下文 */
static int           g_volume_pct = 75;                                          /* g_volume_pct: 当前系统音频输出音量百分比（0~100） */

/**
 * @brief  判断文件名是否以指定扩展名结尾（大小写不敏感）
 * @param  name  待检查的文件名或路径字符串
 * @param  ext   目标扩展名字符串（需含前缀点，如 ".mp3"）
 * @return true 匹配成功，false 不匹配
 */
static bool has_ext(const char *name, const char *ext)
{
    size_t nl = strlen(name);
    size_t el = strlen(ext);
    if (nl <= el) return false;
    const char *p = name + nl - el;
    for (size_t i = 0; i < el; i++) {
        if (tolower((unsigned char)p[i]) != tolower((unsigned char)ext[i])) {
            return false;
        }
    }
    return true;
}

/**
 * @brief  按给定音符频率序列合成 16-bit 单声道 22050Hz PCM WAV 文件（若文件已存在则跳过）
 * @param  path      输出 WAV 文件路径
 * @param  notes     音符基频数组（单位：Hz）
 * @param  note_cnt  音符总数
 * @param  note_dur  单个音符持续时长（单位：秒）
 */
static void generate_demo_wav(const char *path, const double *notes, int note_cnt, double note_dur)
{
    if (access(path, R_OK) == 0) {
        return;
    }
    int sample_rate = 22050;                               /* sample_rate: PCM 采样率（Hz） */
    int samples_per_note = (int)(sample_rate * note_dur);  /* samples_per_note: 单音符采样点数 */
    int total_samples = samples_per_note * note_cnt;       /* total_samples: 整首示范曲总采样点数 */
    uint32_t data_bytes = (uint32_t)(total_samples * 2);   /* data_bytes: PCM 有效数据块字节数（16-bit 每点 2 字节） */
    uint32_t riff_size  = 36 + data_bytes;                 /* riff_size: RIFF 区块长度（总长度减 8 字节） */

    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return;

    /* hdr: 标准 44 字节小端序 RIFF/WAVE PCM 文件头 */
    uint8_t hdr[44] = {
        'R','I','F','F',
        (uint8_t)(riff_size & 0xFF), (uint8_t)((riff_size >> 8) & 0xFF),
        (uint8_t)((riff_size >> 16) & 0xFF), (uint8_t)((riff_size >> 24) & 0xFF),
        'W','A','V','E',
        'f','m','t',' ', 16,0,0,0, 1,0, 1,0,
        (uint8_t)(sample_rate & 0xFF), (uint8_t)((sample_rate >> 8) & 0xFF), 0, 0,
        (uint8_t)((sample_rate * 2) & 0xFF), (uint8_t)(((sample_rate * 2) >> 8) & 0xFF), 0, 0,
        2,0, 16,0,
        'd','a','t','a',
        (uint8_t)(data_bytes & 0xFF), (uint8_t)((data_bytes >> 8) & 0xFF),
        (uint8_t)((data_bytes >> 16) & 0xFF), (uint8_t)((data_bytes >> 24) & 0xFF)
    };
    if (write(fd, hdr, sizeof(hdr)) != (ssize_t)sizeof(hdr)) {
        close(fd);
        return;
    }

    int16_t *pcm = (int16_t *)malloc((size_t)samples_per_note * sizeof(int16_t)); /* pcm: 单音符采样数据临时缓冲区 */
    if (pcm) {
        for (int n = 0; n < note_cnt; n++) {
            double freq = notes[n];
            for (int i = 0; i < samples_per_note; i++) {
                double t = (double)i / (double)sample_rate;
                double env = 1.0; /* env: 音符起音淡入与尾音淡出包络系数，防止切换爆音 */
                if (i < 400) env = (double)i / 400.0;
                else if (i > samples_per_note - 1200) env = (double)(samples_per_note - i) / 1200.0;
                if (env < 0.0) env = 0.0;
                double wave = (freq > 1.0)
                    ? (0.65 * sin(2.0 * M_PI * freq * t) + 0.25 * sin(4.0 * M_PI * freq * t))
                    : 0.0; /* wave: 基频叠加二次谐波的归一化波形振幅 */
                pcm[i] = (int16_t)(wave * env * 12000.0);
            }
            ssize_t wr = write(fd, pcm, (size_t)samples_per_note * sizeof(int16_t));
            (void)wr;
        }
        free(pcm);
    }
    close(fd);
}

/**
 * @brief  若目标路径尚不存在 .lrc 歌词文件，则写入内置示范歌词内容
 * @param  path     目标 .lrc 文件路径
 * @param  content  UTF-8 LRC 歌词正文
 */
static void generate_demo_lrc(const char *path, const char *content)
{
    if (access(path, R_OK) == 0 || !content) {
        return;
    }
    FILE *fp = fopen(path, "wb");
    if (!fp) return;
    fwrite(content, 1, strlen(content), fp);
    fclose(fp);
}

/**
 * @brief  确保本地媒体资源目录存在，并按需生成两首内置示范 WAV 曲目及配套 LRC 歌词
 */
void media_init(void)
{
    mkdir("assets", 0755);
    mkdir("assets/music", 0755);
    mkdir("assets/video", 0755);

    /* melody1/melody2: 内置五声音阶示范曲目音符频率表（单位：Hz） */
    static const double melody1[] = {
        261.63, 293.66, 329.63, 392.00, 440.00, 392.00, 329.63, 293.66,
        329.63, 392.00, 440.00, 523.25, 440.00, 392.00, 329.63, 261.63,
        293.66, 329.63, 392.00, 523.25, 587.33, 523.25, 440.00, 392.00
    };
    static const double melody2[] = {
        392.00, 329.63, 392.00, 523.25, 440.00, 392.00, 329.63, 293.66,
        261.63, 293.66, 329.63, 392.00, 440.00, 392.00, 329.63, 261.63,
        329.63, 392.00, 523.25, 587.33, 523.25, 440.00, 392.00, 523.25
    };
    generate_demo_wav("assets/music/风的轨迹_示范曲.wav", melody1, 24, 0.42);
    generate_demo_wav("assets/music/城市夜色_示范曲.wav", melody2, 24, 0.45);

    generate_demo_lrc(
        "assets/music/风的轨迹_示范曲.lrc",
        "[ti:风的轨迹]\n"
        "[ar:RK3568 示范乐团]\n"
        "[al:山野清风 · Single]\n"
        "[by:C Regex LRC Parser]\n"
        "[00:01.00]春去秋往 一岁又长高\n"
        "[00:02.40]清风拂过 远山的树梢\n"
        "[00:03.80]顺着云海 寻风的轨迹\n"
        "[00:05.20]星河万里 照亮归来路\n"
        "[00:06.60]步履不停 心随远方去\n"
        "[00:08.00]听见风声 轻轻在回响\n"
        "[00:09.20]这一段旋律 伴你走过四季\n");

    generate_demo_lrc(
        "assets/music/城市夜色_示范曲.lrc",
        "[ti:城市夜色]\n"
        "[ar:星夜电台 · 示范曲]\n"
        "[al:霓虹与微光 · EP]\n"
        "[by:C Regex LRC Parser]\n"
        "[00:01.00]晚风吹过 街角的灯火\n"
        "[00:02.50]车流织成 流动的星河\n"
        "[00:04.00]玻璃窗前 映出温柔夜色\n"
        "[00:05.60]耳机里面 单曲循环着歌\n"
        "[00:07.20]漫长夜空 总有一束微光\n"
        "[00:08.80]陪你驶向 明天的朝阳\n");
}

/**
 * @brief  按扩展名白名单扫描指定目录中的媒体文件并填充条目元数据
 * @param  dir_path   目标目录路径
 * @param  exts       以 NULL 结尾的允许扩展名数组
 * @param  out        媒体条目输出数组
 * @param  max_count  最大扫描条数
 * @return 实际扫描到的有效媒体文件数量
 */
static int scan_dir_media(const char *dir_path, const char **exts, media_item_t *out, int max_count)
{
    DIR *dp = opendir(dir_path); /* dp: 目录流句柄 */
    if (!dp) return 0;

    int cnt = 0; /* cnt: 已收集的匹配条目计数 */
    struct dirent *ent;
    while ((ent = readdir(dp)) != NULL && cnt < max_count) {
        if (ent->d_name[0] == '.') continue;
        bool match = false;
        for (int i = 0; exts[i] != NULL; i++) {
            if (has_ext(ent->d_name, exts[i])) {
                match = true;
                break;
            }
        }
        if (!match) continue;

        media_item_t *it = &out[cnt++];
        memset(it, 0, sizeof(*it));
        snprintf(it->filename, sizeof(it->filename), "%.120s", ent->d_name);
        snprintf(it->path, sizeof(it->path), "%.120s/%.120s", dir_path, ent->d_name);

        snprintf(it->name, sizeof(it->name), "%.90s", ent->d_name);
        char *dot = strrchr(it->name, '.');
        if (dot) *dot = '\0';

        /* WAV 文件按头部字节率估算时长；其他音频优先依据配套 LRC 末行时间戳或默认时长估算 */
        struct stat st;
        if (stat(it->path, &st) == 0 && has_ext(ent->d_name, ".wav") && st.st_size > 44) {
            uint32_t byte_rate = 22050 * 2;
            int wfd = open(it->path, O_RDONLY);
            if (wfd >= 0) {
                uint8_t whdr[44];
                if (read(wfd, whdr, sizeof(whdr)) == (ssize_t)sizeof(whdr)) {
                    uint32_t br = (uint32_t)whdr[28] | ((uint32_t)whdr[29] << 8) |
                                  ((uint32_t)whdr[30] << 16) | ((uint32_t)whdr[31] << 24);
                    if (br > 0) byte_rate = br;
                }
                close(wfd);
            }
            it->duration_sec = (int)((st.st_size - 44 + byte_rate / 2) / byte_rate);
            if (it->duration_sec < 1) it->duration_sec = 10;
        } else {
            char lrc_path[300];
            lrc_doc_t doc;
            if (lrc_find_for_audio(it->path, lrc_path, sizeof(lrc_path)) &&
                lrc_parse_file(lrc_path, &doc) == 0 && doc.line_count > 0) {
                int last_sec = (doc.lines[doc.line_count - 1].time_ms + 2500) / 1000;
                it->duration_sec = (last_sec > 3) ? last_sec : 12;
            } else {
                it->duration_sec = 180;
            }
        }
    }
    closedir(dp);
    return cnt;
}

/**
 * @brief  扫描本地音频目录（assets/music）中的音乐文件
 * @param  out        音频条目输出数组
 * @param  max_count  输出数组容量上限
 * @return 扫描到的音频文件数量
 */
int media_scan_music(media_item_t *out, int max_count)
{
    static const char *exts[] = { ".mp3", ".wav", ".ogg", ".flac", ".m4a", NULL };
    return scan_dir_media("assets/music", exts, out, max_count);
}

/**
 * @brief  扫描本地视频目录（assets/video）中的视频文件
 * @param  out        视频条目输出数组
 * @param  max_count  输出数组容量上限
 * @return 扫描到的视频文件数量
 */
int media_scan_video(media_item_t *out, int max_count)
{
    static const char *exts[] = { ".mp4", ".avi", ".mkv", ".webm", ".mov", NULL };
    return scan_dir_media("assets/video", exts, out, max_count);
}

/**
 * @brief  非阻塞检查并回收已自然结束的播放子进程，避免产生僵尸进程
 * @param  p  播放器进程控制块指针
 */
static void poll_proc(player_proc_t *p)
{
    if (p->pid > 0) {
        int status = 0;
        pid_t r = waitpid(p->pid, &status, WNOHANG);
        if (r == p->pid || (r < 0 && errno == ECHILD)) {
            p->pid   = -1;
            p->state = MEDIA_STATE_STOPPED;
        }
    }
}

/**
 * @brief  终止并回收指定播放子进程（优先 SIGTERM 优雅退出，超时后回退 SIGKILL）
 * @param  p  播放器进程控制块指针
 */
static void stop_proc(player_proc_t *p)
{
    if (p->pid > 0) {
        /* 处于 SIGSTOP 挂起态的进程需先唤醒再投递 SIGTERM，避免退出信号被滞留 */
        if (p->state == MEDIA_STATE_PAUSED) {
            kill(p->pid, SIGCONT);
        }
        kill(p->pid, SIGTERM);
        for (int i = 0; i < 10; i++) {
            if (waitpid(p->pid, NULL, WNOHANG) != 0) {
                break;
            }
            usleep(20 * 1000);
        }
        if (waitpid(p->pid, NULL, WNOHANG) == 0) {
            kill(p->pid, SIGKILL);
            waitpid(p->pid, NULL, 0);
        }
        p->pid = -1;
    }
    p->state           = MEDIA_STATE_STOPPED;
    p->paused_accum_ms = 0;
}

/**
 * @brief  通过 SIGSTOP/SIGCONT 切换子进程的暂停与继续播放状态，并维护暂停时长统计
 * @param  p  播放器进程控制块指针
 */
static void toggle_pause_proc(player_proc_t *p)
{
    poll_proc(p);
    if (p->pid <= 0) return;

    if (p->state == MEDIA_STATE_PLAYING) {
        kill(p->pid, SIGSTOP);
        p->state    = MEDIA_STATE_PAUSED;
        p->pause_ms = monotonic_now_ms();
    } else if (p->state == MEDIA_STATE_PAUSED) {
        kill(p->pid, SIGCONT);
        p->paused_accum_ms += (monotonic_now_ms() - p->pause_ms);
        p->state = MEDIA_STATE_PLAYING;
    }
}

/**
 * @brief  计算指定播放子进程当前已播放的有效毫秒数
 * @param  p  播放器进程控制块指针
 * @return 已播放毫秒数（不含累计暂停时长），停止状态返回 0
 */
static int get_elapsed_ms_proc(player_proc_t *p)
{
    poll_proc(p);
    if (p->state == MEDIA_STATE_STOPPED) return 0;
    int64_t ref = (p->state == MEDIA_STATE_PAUSED) ? p->pause_ms : monotonic_now_ms(); /* ref: 计时基准毫秒时间戳 */
    int64_t ms = (ref - p->start_ms) - p->paused_accum_ms;
    return ms > 0 ? (int)ms : 0;
}

/**
 * @brief  派生子进程并将标准输入/输出/错误重定向至 /dev/null 后执行目标命令
 * @param  argv  以 NULL 结尾的 execvp 参数数组
 * @return 父进程返回子进程 PID（失败返回 -1）
 */
static pid_t spawn_cmd(char *const argv[])
{
    pid_t pid = fork();
    if (pid == 0) {
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            dup2(devnull, STDOUT_FILENO);
            dup2(devnull, STDERR_FILENO);
            close(devnull);
        }
        execvp(argv[0], argv);
        /* execvp 失败时调用 _exit 避免刷新父进程 stdio 缓冲区或触发父进程 atexit 钩子 */
        _exit(127);
    }
    return pid;
}

/**
 * @brief  根据音频扩展名与系统已安装播放器按优先级拉起后台音频播放子进程
 * @param  path  目标音频文件路径
 * @return 0 启动成功，-1 文件不可读或无可用播放器
 */
int media_music_play(const char *path)
{
    if (!path || access(path, R_OK) != 0) {
        return -1;
    }
    stop_proc(&g_music_proc);

    pid_t pid = -1; /* pid: 新创建的音频播放子进程 ID */
    if (has_ext(path, ".wav") && access("/usr/bin/aplay", X_OK) == 0) {
        char *argv[] = { "aplay", "-q", (char *)path, NULL };
        pid = spawn_cmd(argv);
    } else if (has_ext(path, ".mp3") && access("/usr/bin/mpg123", X_OK) == 0) {
        char *argv[] = { "mpg123", "-q", (char *)path, NULL };
        pid = spawn_cmd(argv);
    } else if (has_ext(path, ".mp3") && access("/usr/bin/madplay", X_OK) == 0) {
        char *argv[] = { "madplay", "-Q", (char *)path, NULL };
        pid = spawn_cmd(argv);
    } else if (access("/usr/bin/mplayer", X_OK) == 0) {
        char *argv[] = { "mplayer", "-really-quiet", "-novideo", (char *)path, NULL };
        pid = spawn_cmd(argv);
    } else if (access("/usr/bin/gst-play-1.0", X_OK) == 0) {
        char *argv[] = { "gst-play-1.0", "--no-interactive", (char *)path, NULL };
        pid = spawn_cmd(argv);
    }

    if (pid <= 0) {
        LOG_W("[Media] 启动音乐播放进程失败: %s", path);
        return -1;
    }
    g_music_proc.pid             = pid;
    g_music_proc.state           = MEDIA_STATE_PLAYING;
    g_music_proc.start_ms        = monotonic_now_ms();
    g_music_proc.paused_accum_ms = 0;
    LOG_I("[Media] 开始播放音频 (pid=%d): %s", pid, path);
    return 0;
}

/**
 * @brief  切换音频播放进程的暂停/恢复状态
 */
void media_music_toggle_pause(void) { toggle_pause_proc(&g_music_proc); }

/**
 * @brief  停止当前音频播放并回收子进程
 */
void media_music_stop(void)         { stop_proc(&g_music_proc); }

/**
 * @brief  获取音频播放当前状态
 * @return 当前音频播放状态枚举值
 */
media_state_t media_music_get_state(void)
{
    poll_proc(&g_music_proc);
    return g_music_proc.state;
}

/**
 * @brief  获取当前音频已播放秒数
 * @return 已播放有效秒数
 */
int media_music_get_elapsed_sec(void) { return get_elapsed_ms_proc(&g_music_proc) / 1000; }

/**
 * @brief  获取当前音频已播放毫秒数
 * @return 已播放有效毫秒数
 */
int media_music_get_elapsed_ms(void)  { return get_elapsed_ms_proc(&g_music_proc); }

/**
 * @brief  设置系统音频输出音量百分比（0~100），通过双 fork 异步调用 amixer 避免僵尸进程与阻塞 UI
 * @param  percent  目标音量百分比
 */
void media_set_volume(int percent)
{
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    g_volume_pct = percent;

    if (access("/usr/bin/amixer", X_OK) != 0) {
        return;
    }

    char pct_str[16];
    snprintf(pct_str, sizeof(pct_str), "%d%%", percent);

    /* 双 fork 派发短生命周期 amixer 子进程，父进程立即回收中间子进程避免阻塞 UI 与僵尸进程 */
    pid_t pid = fork();
    if (pid == 0) {
        pid_t gpid = fork();
        if (gpid == 0) {
            int devnull = open("/dev/null", O_RDWR);
            if (devnull >= 0) {
                dup2(devnull, STDIN_FILENO);
                dup2(devnull, STDOUT_FILENO);
                dup2(devnull, STDERR_FILENO);
                close(devnull);
            }
            char *argv[] = { "amixer", "-q", "sset", "Master", pct_str, NULL };
            execvp(argv[0], argv);
            _exit(127);
        }
        _exit(0);
    } else if (pid > 0) {
        waitpid(pid, NULL, 0);
    }
}

/**
 * @brief  获取当前记录的系统音频音量百分比
 * @return 0~100 音量百分比
 */
int media_get_volume(void)
{
    return g_volume_pct;
}

/**
 * @brief  启动后台视频播放子进程，并针对目标平台适配视频输出后端与缩放参数
 * @param  path  目标视频文件路径
 * @param  x     视口 X 坐标（保留参数）
 * @param  y     视口 Y 坐标（保留参数）
 * @param  w     期望渲染宽度（像素，RK3568 模式下按偶数对齐后传给 mplayer scale 滤镜）
 * @param  h     期望渲染高度（像素，RK3568 模式下按偶数对齐后传给 mplayer scale 滤镜）
 * @return 0 启动成功，-1 文件不可读或无可用视频播放器
 */
int media_video_play(const char *path, int x, int y, int w, int h)
{
    if (!path || access(path, R_OK) != 0) {
        return -1;
    }
    /* 视频启动前先停止背景音乐，避免与视频音轨发生 ALSA 设备争用或混音 */
    media_music_stop();
    stop_proc(&g_video_proc);

    pid_t pid = -1; /* pid: 新创建的视频播放子进程 ID */
#if defined(IM_TARGET_RK3568)
    (void)x; (void)y;
    if (access("/usr/bin/mplayer", X_OK) == 0) {
        char vf[96], asp[64]; /* vf/asp: mplayer 视频缩放滤镜与宽高比命令行参数缓冲区 */
        /*
         * MPlayer 1.3.0 的 fbdev2 驱动固定将视频居中绘制于 /dev/fb0 (1024x600) 中心区域。
         * 全屏影院界面预留顶栏 60px (y=0..60) 与底栏 60px (y=540..600)，中央视频区为 1024x480 (y=60..540)；
         * 宽高按偶数像素对齐并配合 -vf scale=W:H -aspect W:H，可使 fbdev2 绘制区域与 UI 视口精确重合。
         */
        int aw = (w > 64) ? (w & ~1) : 1024; /* aw: 偶数像素对齐后的视频渲染宽度 */
        int ah = (h > 64) ? (h & ~1) : 480;  /* ah: 偶数像素对齐后的视频渲染高度 */
        snprintf(vf, sizeof(vf), "scale=%d:%d", aw, ah);
        snprintf(asp, sizeof(asp), "%d:%d", aw, ah);
        char *argv[] = {
            "mplayer", "-really-quiet", "-noconsolecontrols",
            "-vo", "fbdev2",
            "-vf", vf,
            "-aspect", asp,
            (char *)path, NULL
        };
        LOG_I("[Media] RK3568 mplayer 全屏居中视口: %dx%d", aw, ah);
        pid = spawn_cmd(argv);
    } else if (access("/usr/bin/gst-play-1.0", X_OK) == 0) {
        char *argv[] = { "gst-play-1.0", "--no-interactive", (char *)path, NULL };
        pid = spawn_cmd(argv);
    }
#else
    (void)x; (void)y; (void)w; (void)h;
    if (access("/usr/bin/gst-play-1.0", X_OK) == 0) {
        char *argv[] = { "gst-play-1.0", "--no-interactive", (char *)path, NULL };
        pid = spawn_cmd(argv);
    } else if (access("/usr/bin/mplayer", X_OK) == 0) {
        char *argv[] = { "mplayer", "-really-quiet", (char *)path, NULL };
        pid = spawn_cmd(argv);
    }
#endif

    if (pid <= 0) {
        LOG_W("[Media] 启动视频播放进程失败: %s", path);
        return -1;
    }
    g_video_proc.pid             = pid;
    g_video_proc.state           = MEDIA_STATE_PLAYING;
    g_video_proc.start_ms        = monotonic_now_ms();
    g_video_proc.paused_accum_ms = 0;
    LOG_I("[Media] 开始播放视频 (pid=%d): %s", pid, path);
    return 0;
}

/**
 * @brief  切换视频播放进程的暂停/恢复状态
 */
void media_video_toggle_pause(void) { toggle_pause_proc(&g_video_proc); }

/**
 * @brief  停止当前视频播放并回收子进程
 */
void media_video_stop(void)         { stop_proc(&g_video_proc); }

/**
 * @brief  获取视频播放当前状态
 * @return 当前视频播放状态枚举值
 */
media_state_t media_video_get_state(void)
{
    poll_proc(&g_video_proc);
    return g_video_proc.state;
}

/**
 * @brief  获取当前视频已播放秒数
 * @return 已播放有效秒数
 */
int media_video_get_elapsed_sec(void) { return get_elapsed_ms_proc(&g_video_proc) / 1000; }

/**
 * @brief  停止并回收全部音频与视频播放子进程
 */
void media_shutdown(void)
{
    stop_proc(&g_music_proc);
    stop_proc(&g_video_proc);
}
