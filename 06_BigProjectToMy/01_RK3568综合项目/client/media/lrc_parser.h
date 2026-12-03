/**
 * @file    lrc_parser.h
 * @brief   基于 POSIX C 正则表达式 (<regex.h>) 的 LRC 歌词解析器接口声明
 * @details 使用 POSIX 扩展正则表达式 (REG_EXTENDED) 解析标准及增强 LRC 文件，
 *          支持元信息标签 ([ti]/[ar]/[al]/[by]/[offset])、单行多时间戳、
 *          百分秒/毫秒精度、内联逐字标签清洗、UTF-8 BOM 跳过及按时间戳稳定排序。
 */

#ifndef __LRC_PARSER_H__
#define __LRC_PARSER_H__

#include <stdbool.h>
#include <stddef.h>

/* 单首歌曲支持的最大歌词行数与单行歌词最大字节数 */
#define LRC_MAX_LINES      512
#define LRC_LINE_TEXT_MAX  256

/**
 * @brief 单条已解析歌词记录结构体
 */
typedef struct {
    int  time_ms;                   /* time_ms: 歌词触发时间戳（单位：毫秒，已叠加 offset） */
    char text[LRC_LINE_TEXT_MAX];   /* text: 歌词正文（UTF-8，已清除首尾空白与增强逐字时间标签） */
} lrc_line_t;

/**
 * @brief 完整 LRC 歌词文档结构体
 */
typedef struct {
    char       title[128];              /* title: [ti:...] 解析出的歌曲标题 */
    char       artist[128];             /* artist: [ar:...] 解析出的演唱者 */
    char       album[128];              /* album: [al:...] 解析出的专辑名称 */
    char       by[64];                  /* by: [by:...] 解析出的歌词制作者 */
    int        offset_ms;               /* offset_ms: [offset:...] 解析出的整体时间偏移（毫秒） */
    int        line_count;              /* line_count: 有效歌词总行数 */
    lrc_line_t lines[LRC_MAX_LINES];    /* lines: 按 time_ms 升序排列的歌词数组 */
} lrc_doc_t;

/**
 * @brief  使用 POSIX C 正则表达式从内存字符串解析 LRC 歌词文档
 * @param  content  以 '\0' 结尾的 LRC 文本内容（支持 UTF-8 BOM、LF/CRLF/CR 换行）
 * @param  out      输出解析结果结构体指针
 * @return 0 解析成功，-1 参数非法或正则编译失败
 */
int lrc_parse_string(const char *content, lrc_doc_t *out);

/**
 * @brief  从磁盘读取 .lrc 文件并通过正则解析为歌词文档
 * @param  lrc_path  LRC 文件路径
 * @param  out       输出解析结果结构体指针
 * @return 0 读取并解析成功，-1 文件不可读、超限或解析失败
 */
int lrc_parse_file(const char *lrc_path, lrc_doc_t *out);

/**
 * @brief  根据音频文件路径自动查找同目录同名 .lrc / .LRC 歌词文件
 * @param  audio_path    音频文件路径（如 "assets/music/demo.mp3"）
 * @param  out_lrc_path  输出找到的歌词文件路径缓冲区
 * @param  out_sz        输出缓冲区字节大小
 * @return true 找到可读歌词文件，false 未找到
 */
bool lrc_find_for_audio(const char *audio_path, char *out_lrc_path, size_t out_sz);

/**
 * @brief  按当前播放毫秒数二分查找当前应高亮显示的歌词行下标
 * @param  doc         已解析并排序的歌词文档指针
 * @param  elapsed_ms  当前已播放时间（单位：毫秒）
 * @return 激活歌词行下标（0 ~ line_count-1）；若处于前奏等待期或无歌词则返回 -1
 */
int lrc_find_active_index(const lrc_doc_t *doc, int elapsed_ms);

#endif /* __LRC_PARSER_H__ */
