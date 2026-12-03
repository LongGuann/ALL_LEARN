/**
 * @file    lrc_parser.c
 * @brief   基于 POSIX C 正则表达式 (<regex.h>) 的 LRC 歌词解析引擎实现
 * @details 严格使用 POSIX ERE (REG_EXTENDED) 完成三类正则匹配：
 *          1. 元信息标签正则：^[[:space:]]*\[(ti|ar|al|by|offset)[[:space:]]*:[[:space:]]*([^]]*)\]
 *          2. 时间戳标签正则：\[([0-9]{1,3}):([0-9]{2})([.:]([0-9]{1,3}))?\]（支持同行多时间戳）
 *          3. 增强逐字标签正则：<[0-9]{1,3}:[0-9]{2}([.:][0-9]{1,3})?>（自动清洗内联时间标签）
 */

#include "lrc_parser.h"

#include <ctype.h>
#include <regex.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

/* 单个 LRC 文件最大允许读取字节数（512KB，防止异常大文件耗尽嵌入式内存） */
#define LRC_MAX_FILE_SIZE (512 * 1024)
/* 单行最多支持的同时出现的时间戳个数（如副歌复用行 [00:30.00][01:45.00]） */
#define LRC_MAX_LINE_TS   16

/**
 * @brief  从正则匹配子串切片安全拷贝并去除首尾空白字符
 * @param  src     源行首地址
 * @param  so      子串起始偏移（rm_so）
 * @param  eo      子串结束偏移（rm_eo）
 * @param  dst     目标输出缓冲区
 * @param  dst_sz  目标缓冲区字节大小
 */
static void copy_trimmed_slice(const char *src, regoff_t so, regoff_t eo, char *dst, size_t dst_sz)
{
    if (!dst || dst_sz == 0) return;
    dst[0] = '\0';
    if (!src || so < 0 || eo <= so) return;

    const char *p = src + so;
    const char *e = src + eo;
    while (p < e && isspace((unsigned char)*p)) p++;
    while (e > p && isspace((unsigned char)*(e - 1))) e--;

    size_t n = (size_t)(e - p);
    if (n >= dst_sz) n = dst_sz - 1;
    memcpy(dst, p, n);
    dst[n] = '\0';
}

/**
 * @brief  将正则捕获的十进制数字切片解析为非负整数
 * @param  src  源字符串首地址
 * @param  so   数字起始偏移
 * @param  eo   数字结束偏移
 * @return 解析得到的整数值
 */
static int parse_uint_slice(const char *src, regoff_t so, regoff_t eo)
{
    if (!src || so < 0 || eo <= so) return 0;
    int val = 0;
    for (regoff_t i = so; i < eo; i++) {
        if (src[i] >= '0' && src[i] <= '9') {
            val = val * 10 + (src[i] - '0');
        }
    }
    return val;
}

/**
 * @brief  使用已编译正则清除增强型 LRC 中的内联逐字时间戳（如 <00:12.34>）并去除首尾空白
 * @param  re_inline  已编译的增强时间标签正则对象
 * @param  raw        原始歌词正文
 * @param  out        清洗后的输出缓冲区
 * @param  out_sz     输出缓冲区字节大小
 */
static void clean_lyric_text(const regex_t *re_inline, const char *raw, char *out, size_t out_sz)
{
    if (!out || out_sz == 0) return;
    out[0] = '\0';
    if (!raw) return;

    char tmp[LRC_LINE_TEXT_MAX]; /* tmp: 剔除内联时间标签后的中间缓冲 */
    size_t wpos = 0;
    const char *cur = raw;
    regmatch_t pm[1];

    while (*cur && wpos + 1 < sizeof(tmp)) {
        if (regexec(re_inline, cur, 1, pm, 0) == 0 && pm[0].rm_so >= 0) {
            size_t chunk = (size_t)pm[0].rm_so;
            if (wpos + chunk >= sizeof(tmp)) {
                chunk = sizeof(tmp) - 1 - wpos;
            }
            if (chunk > 0) {
                memcpy(tmp + wpos, cur, chunk);
                wpos += chunk;
            }
            cur += pm[0].rm_eo;
        } else {
            size_t rem = strlen(cur);
            if (wpos + rem >= sizeof(tmp)) {
                rem = sizeof(tmp) - 1 - wpos;
            }
            memcpy(tmp + wpos, cur, rem);
            wpos += rem;
            break;
        }
    }
    tmp[wpos] = '\0';

    copy_trimmed_slice(tmp, 0, (regoff_t)wpos, out, out_sz);
}

/**
 * @brief  对歌词数组按 time_ms 执行稳定插入排序（保留同时间戳行的原始出现顺序）
 * @param  lines  歌词条目数组
 * @param  cnt    有效条目数
 */
static void sort_lines_stable(lrc_line_t *lines, int cnt)
{
    for (int i = 1; i < cnt; i++) {
        lrc_line_t key = lines[i];
        int j = i - 1;
        while (j >= 0 && lines[j].time_ms > key.time_ms) {
            lines[j + 1] = lines[j];
            j--;
        }
        lines[j + 1] = key;
    }
}

/**
 * @brief  使用 POSIX C 正则表达式从内存文本解析 LRC 歌词文档
 * @param  content  以 '\0' 结尾的 LRC 字符串
 * @param  out      输出文档结构体指针
 * @return 0 解析成功，-1 参数非法或正则编译失败
 */
int lrc_parse_string(const char *content, lrc_doc_t *out)
{
    if (!content || !out) return -1;
    memset(out, 0, sizeof(*out));

    /* 1. 编译三组 POSIX 扩展正则表达式 (REG_EXTENDED) */
    regex_t re_meta;   /* re_meta: 匹配 [ti:]/[ar:]/[al:]/[by:]/[offset:] 元信息标签 */
    regex_t re_time;   /* re_time: 匹配 [mm:ss]、[mm:ss.xx]、[mm:ss.xxx]、[mm:ss:xx] 时间戳 */
    regex_t re_inline; /* re_inline: 匹配增强 LRC 的 <mm:ss.xx> 内联逐字时间标签 */

    const char *pat_meta   = "^[[:space:]]*\\[(ti|ar|al|by|offset)[[:space:]]*:[[:space:]]*([^]]*)\\]";
    const char *pat_time   = "\\[([0-9]{1,3}):([0-9]{2})([.:]([0-9]{1,3}))?\\]";
    const char *pat_inline = "<[0-9]{1,3}:[0-9]{2}([.:][0-9]{1,3})?>";

    if (regcomp(&re_meta, pat_meta, REG_EXTENDED | REG_ICASE) != 0) {
        return -1;
    }
    if (regcomp(&re_time, pat_time, REG_EXTENDED) != 0) {
        regfree(&re_meta);
        return -1;
    }
    if (regcomp(&re_inline, pat_inline, REG_EXTENDED) != 0) {
        regfree(&re_meta);
        regfree(&re_time);
        return -1;
    }

    /* 2. 跳过 UTF-8 BOM (EF BB BF) */
    const char *p = content;
    if ((unsigned char)p[0] == 0xEF &&
        (unsigned char)p[1] == 0xBB &&
        (unsigned char)p[2] == 0xBF) {
        p += 3;
    }

    /* 3. 逐行扫描并依次应用正则提取时间戳与元信息 */
    char line_buf[1024]; /* line_buf: 当前正在解析的单行副本缓冲区 */
    while (*p != '\0') {
        const char *eol = p;
        while (*eol != '\0' && *eol != '\n' && *eol != '\r') {
            eol++;
        }
        size_t len = (size_t)(eol - p);
        if (len >= sizeof(line_buf)) len = sizeof(line_buf) - 1;
        memcpy(line_buf, p, len);
        line_buf[len] = '\0';

        /* 推进到下一行起点（兼容 CRLF / LF / CR） */
        p = eol;
        if (*p == '\r') p++;
        if (*p == '\n') p++;

        if (len == 0) continue;

        /* 3.1 优先匹配行内所有 [mm:ss.xx] 时间戳（支持单行多时间戳复用） */
        int ts_ms[LRC_MAX_LINE_TS]; /* ts_ms: 当前行匹配到的时间戳列表（毫秒） */
        int ts_cnt = 0;
        const char *scan = line_buf;
        const char *text_start = NULL;
        regmatch_t tm[5];

        while (ts_cnt < LRC_MAX_LINE_TS && regexec(&re_time, scan, 5, tm, 0) == 0) {
            int mins = parse_uint_slice(scan, tm[1].rm_so, tm[1].rm_eo);
            int secs = parse_uint_slice(scan, tm[2].rm_so, tm[2].rm_eo);
            int frac_ms = 0;

            if (tm[4].rm_so >= 0 && tm[4].rm_eo > tm[4].rm_so) {
                int flen = (int)(tm[4].rm_eo - tm[4].rm_so);
                int fval = parse_uint_slice(scan, tm[4].rm_so, tm[4].rm_eo);
                if (flen == 1)      frac_ms = fval * 100;
                else if (flen == 2) frac_ms = fval * 10;
                else                frac_ms = fval;
            }

            ts_ms[ts_cnt++] = mins * 60000 + secs * 1000 + frac_ms;
            scan += tm[0].rm_eo;
            text_start = scan;
        }

        if (ts_cnt > 0 && text_start) {
            char cleaned[LRC_LINE_TEXT_MAX];
            clean_lyric_text(&re_inline, text_start, cleaned, sizeof(cleaned));
            if (cleaned[0] != '\0') {
                for (int i = 0; i < ts_cnt && out->line_count < LRC_MAX_LINES; i++) {
                    lrc_line_t *slot = &out->lines[out->line_count++];
                    slot->time_ms = ts_ms[i];
                    snprintf(slot->text, sizeof(slot->text), "%s", cleaned);
                }
            }
            continue;
        }

        /* 3.2 非时间戳行则匹配元信息标签 ([ti]/[ar]/[al]/[by]/[offset]) */
        regmatch_t mm[3];
        if (regexec(&re_meta, line_buf, 3, mm, 0) == 0) {
            char tag[16];
            char val[128];
            copy_trimmed_slice(line_buf, mm[1].rm_so, mm[1].rm_eo, tag, sizeof(tag));
            copy_trimmed_slice(line_buf, mm[2].rm_so, mm[2].rm_eo, val, sizeof(val));

            if (strcasecmp(tag, "ti") == 0) {
                snprintf(out->title, sizeof(out->title), "%s", val);
            } else if (strcasecmp(tag, "ar") == 0) {
                snprintf(out->artist, sizeof(out->artist), "%s", val);
            } else if (strcasecmp(tag, "al") == 0) {
                snprintf(out->album, sizeof(out->album), "%s", val);
            } else if (strcasecmp(tag, "by") == 0) {
                snprintf(out->by, sizeof(out->by), "%.63s", val);
            } else if (strcasecmp(tag, "offset") == 0) {
                out->offset_ms = atoi(val);
            }
        }
    }

    regfree(&re_meta);
    regfree(&re_time);
    regfree(&re_inline);

    /* 4. 应用整体时间偏移量并按时间戳稳定升序排序 */
    if (out->offset_ms != 0) {
        for (int i = 0; i < out->line_count; i++) {
            out->lines[i].time_ms += out->offset_ms;
            if (out->lines[i].time_ms < 0) {
                out->lines[i].time_ms = 0;
            }
        }
    }
    sort_lines_stable(out->lines, out->line_count);
    return 0;
}

/**
 * @brief  从本地磁盘读取 LRC 文件并调用正则引擎解析
 * @param  lrc_path  LRC 文件路径
 * @param  out       输出歌词文档结构体指针
 * @return 0 成功，-1 失败
 */
int lrc_parse_file(const char *lrc_path, lrc_doc_t *out)
{
    if (!lrc_path || !out) return -1;

    struct stat st;
    if (stat(lrc_path, &st) != 0 || st.st_size <= 0 || st.st_size > LRC_MAX_FILE_SIZE) {
        return -1;
    }

    FILE *fp = fopen(lrc_path, "rb");
    if (!fp) return -1;

    char *buf = (char *)malloc((size_t)st.st_size + 1);
    if (!buf) {
        fclose(fp);
        return -1;
    }

    size_t got = fread(buf, 1, (size_t)st.st_size, fp);
    fclose(fp);
    buf[got] = '\0';

    int rc = lrc_parse_string(buf, out);
    free(buf);
    return rc;
}

/**
 * @brief  查找与指定音频文件同名的 .lrc / .LRC 歌词文件
 * @param  audio_path    音频文件路径
 * @param  out_lrc_path  输出歌词路径缓冲区
 * @param  out_sz        输出缓冲区字节长度
 * @return true 找到可读歌词文件，false 未找到
 */
bool lrc_find_for_audio(const char *audio_path, char *out_lrc_path, size_t out_sz)
{
    if (!audio_path || !out_lrc_path || out_sz == 0) return false;
    out_lrc_path[0] = '\0';

    const char *dot = strrchr(audio_path, '.');
    const char *slash = strrchr(audio_path, '/');
    size_t base_len = (dot && (!slash || dot > slash))
                          ? (size_t)(dot - audio_path)
                          : strlen(audio_path);

    static const char *exts[] = { ".lrc", ".LRC", NULL };
    for (int i = 0; exts[i] != NULL; i++) {
        if (base_len + strlen(exts[i]) + 1 > out_sz) continue;
        memcpy(out_lrc_path, audio_path, base_len);
        strcpy(out_lrc_path + base_len, exts[i]);
        if (access(out_lrc_path, R_OK) == 0) {
            return true;
        }
    }

    out_lrc_path[0] = '\0';
    return false;
}

/**
 * @brief  按已播放毫秒数二分查找当前激活歌词行索引
 * @param  doc         歌词文档指针
 * @param  elapsed_ms  当前已播放时间（毫秒）
 * @return 激活歌词行下标，若尚未到首句或文档为空则返回 -1
 */
int lrc_find_active_index(const lrc_doc_t *doc, int elapsed_ms)
{
    if (!doc || doc->line_count <= 0) return -1;
    if (elapsed_ms < doc->lines[0].time_ms) return -1;

    int lo = 0;
    int hi = doc->line_count - 1;
    int ans = 0;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        if (doc->lines[mid].time_ms <= elapsed_ms) {
            ans = mid;
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return ans;
}
