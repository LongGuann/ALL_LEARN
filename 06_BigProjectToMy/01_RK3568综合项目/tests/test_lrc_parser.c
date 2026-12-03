/**
 * @file    test_lrc_parser.c
 * @brief   基于 POSIX C 正则表达式的 LRC 歌词解析器单元测试
 */

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "media/lrc_parser.h"

static void test_basic_and_metadata(void)
{
    const char *sample =
        "\xEF\xBB\xBF"
        "[ti:食通万物 修心修身]\r\n"
        "[ar:HOYO-MiX、Hanser、Sān-Z]\r\n"
        "[al:食通万物 修心修身 - Single]\r\n"
        "[by:TestSuite]\n"
        "[00:01.50]春去秋往 一岁又长高\n"
        "[00:05.250]夏练功法 冬练贴肥膘\n"
        "[00:09:40]义胆侠肝 威武又可靠\n"
        "[00:13]惠了襟衣 修心何必招摇\n";

    lrc_doc_t doc;
    assert(lrc_parse_string(sample, &doc) == 0);
    assert(strcmp(doc.title, "食通万物 修心修身") == 0);
    assert(strcmp(doc.artist, "HOYO-MiX、Hanser、Sān-Z") == 0);
    assert(strcmp(doc.album, "食通万物 修心修身 - Single") == 0);
    assert(strcmp(doc.by, "TestSuite") == 0);
    assert(doc.offset_ms == 0);
    assert(doc.line_count == 4);

    assert(doc.lines[0].time_ms == 1500);
    assert(strcmp(doc.lines[0].text, "春去秋往 一岁又长高") == 0);

    assert(doc.lines[1].time_ms == 5250);
    assert(strcmp(doc.lines[1].text, "夏练功法 冬练贴肥膘") == 0);

    assert(doc.lines[2].time_ms == 9400);
    assert(strcmp(doc.lines[2].text, "义胆侠肝 威武又可靠") == 0);

    assert(doc.lines[3].time_ms == 13000);
    assert(strcmp(doc.lines[3].text, "惠了襟衣 修心何必招摇") == 0);

    /* 二分查找验证 */
    assert(lrc_find_active_index(&doc, 0) == -1);
    assert(lrc_find_active_index(&doc, 1499) == -1);
    assert(lrc_find_active_index(&doc, 1500) == 0);
    assert(lrc_find_active_index(&doc, 5249) == 0);
    assert(lrc_find_active_index(&doc, 5250) == 1);
    assert(lrc_find_active_index(&doc, 10000) == 2);
    assert(lrc_find_active_index(&doc, 99999) == 3);
}

static void test_multi_timestamps_sorting_offset_and_inline_strip(void)
{
    const char *sample =
        "[offset:500]\n"
        "[00:20.00][00:05.00]副歌重复句\n"
        "[00:10.5]<00:10.50>清<00:10.80>风<00:11.10>拂过\n"
        "[00:02.00]   \n"
        "无效普通文本行应自动忽略\n";

    lrc_doc_t doc;
    assert(lrc_parse_string(sample, &doc) == 0);
    assert(doc.offset_ms == 500);
    assert(doc.line_count == 3);

    assert(doc.lines[0].time_ms == 5500);
    assert(strcmp(doc.lines[0].text, "副歌重复句") == 0);

    assert(doc.lines[1].time_ms == 11000);
    assert(strcmp(doc.lines[1].text, "清风拂过") == 0);

    assert(doc.lines[2].time_ms == 20500);
    assert(strcmp(doc.lines[2].text, "副歌重复句") == 0);
}

static void test_assets_lrc_files(void)
{
    char lrc_path[256];
    if (lrc_find_for_audio("assets/music/test_flute_and_drums.mp3", lrc_path, sizeof(lrc_path))) {
        lrc_doc_t doc;
        assert(lrc_parse_file(lrc_path, &doc) == 0);
        assert(doc.line_count >= 5);
        assert(doc.title[0] != '\0');
    }
}

int main(void)
{
    test_basic_and_metadata();
    test_multi_timestamps_sorting_offset_and_inline_strip();
    test_assets_lrc_files();
    printf("[PASS] test_lrc_parser: C POSIX regex LRC parser tests all passed!\n");
    return 0;
}
