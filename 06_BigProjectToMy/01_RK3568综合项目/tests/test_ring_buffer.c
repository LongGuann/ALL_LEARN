#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "log.h"
#include "protocol.h"
#include "ring_buffer.h"

/* 辅助：打包一帧协议数据到缓冲区，返回总字节数 */
static size_t pack_frame(uint8_t *dst, uint16_t cmd, const char *json_body)
{
    uint32_t body_len = (uint32_t)strlen(json_body);
    pkg_header_t hdr;
    assert(pkg_header_encode(&hdr, cmd, body_len) == 0);

    memcpy(dst, &hdr, PKG_HEADER_SIZE);
    memcpy(dst + PKG_HEADER_SIZE, json_body, body_len);
    return PKG_HEADER_SIZE + body_len;
}

/*
 * 模拟服务端/客户端从 RingBuffer 中尝试拆出一帧完整协议包
 * 返回:
 *   1 -> 成功拆出一帧（写入 out_cmd 和 out_body，自动补 '\0'）
 *   0 -> 数据还不够一整包（半包），需要等待下次 recv()
 *  -1 -> 发现非法魔数，已丢弃 1 字节用于重新对齐（防脏数据死循环）
 */
static int try_unpack_frame(ring_buffer_t *rb, uint16_t *out_cmd, char *out_body, size_t max_body)
{
    /* Step 1: 连包头都不够，直接等下次数据 */
    if (rb_readable(rb) < PKG_HEADER_SIZE) {
        return 0;
    }

    /* Step 2: 偷看包头（不消费！因为后面 body 可能还没到齐） */
    pkg_header_t raw_hdr;
    rb_peek(rb, &raw_hdr, PKG_HEADER_SIZE);

    uint16_t cmd = 0;
    uint32_t body_len = 0;
    if (pkg_header_decode(&raw_hdr, &cmd, &body_len) != 0) {
        /* 魔数不对：丢弃 1 字节，尝试向后滑动重新寻找 0xAA55AA55 */
        rb_consume(rb, 1);
        return -1;
    }

    /* Step 3: 检查一整包（包头 + 负载）是否全部到齐 */
    size_t total_len = PKG_HEADER_SIZE + body_len;
    if (rb_readable(rb) < total_len) {
        return 0; /* 半包：包头和数据都完好留在 RingBuffer 中 */
    }

    /* Step 4: 整包到齐，正式出队！ */
    assert(body_len < max_body);
    rb_consume(rb, PKG_HEADER_SIZE);
    size_t n = rb_read(rb, out_body, body_len);
    assert(n == body_len);
    out_body[body_len] = '\0';
    *out_cmd = cmd;
    return 1;
}

/* 测试 1: 基本写入、偷看、读取与空满边界 */
static void test_basic_rw(void)
{
    ring_buffer_t rb;
    assert(rb_init(&rb, 10) == 0);
    assert(rb_readable(&rb) == 0);
    assert(rb_writable(&rb) == 10);

    /* 写入 6 字节 */
    assert(rb_write(&rb, "abcdef", 6) == 6);
    assert(rb_readable(&rb) == 6);
    assert(rb_writable(&rb) == 4);

    /* 尝试写入 8 字节，但只剩 4 字节空间 -> 只能写入 4 字节且绝不覆盖旧数据 */
    assert(rb_write(&rb, "12345678", 8) == 4);
    assert(rb_readable(&rb) == 10);
    assert(rb_writable(&rb) == 0);

    /* 偷看前 5 字节：不应减少 readable */
    char tmp[16] = {0};
    assert(rb_peek(&rb, tmp, 5) == 5);
    assert(memcmp(tmp, "abcde", 5) == 0);
    assert(rb_readable(&rb) == 10);

    /* 读取全部 10 字节 */
    memset(tmp, 0, sizeof(tmp));
    assert(rb_read(&rb, tmp, 10) == 10);
    assert(memcmp(tmp, "abcdef1234", 10) == 0);
    assert(rb_readable(&rb) == 0);
    assert(rb_writable(&rb) == 10);

    rb_destroy(&rb);
    LOG_I("[PASS] test_basic_rw");
}

/* 测试 2: 指针绕回 (wrap-around) 边界测试 */
static void test_wrap_around(void)
{
    ring_buffer_t rb;
    assert(rb_init(&rb, 8) == 0);

    char out[16] = {0};

    /* 写入 6 字节，读出 4 字节 -> head=4, tail=6, size=2 */
    assert(rb_write(&rb, "123456", 6) == 6);
    assert(rb_read(&rb, out, 4) == 4);
    assert(memcmp(out, "1234", 4) == 0);

    /* 再写入 5 字节 -> 末尾剩 2 字节，绕回开头写 3 字节 -> tail=3, size=7 */
    assert(rb_write(&rb, "ABCDE", 5) == 5);
    assert(rb_readable(&rb) == 7);

    /* 绕回偷看全部 7 字节，应为 "56ABCDE" */
    memset(out, 0, sizeof(out));
    assert(rb_peek(&rb, out, 7) == 7);
    assert(memcmp(out, "56ABCDE", 7) == 0);

    /* 消费 2 字节，再读出剩余 5 字节，应为 "ABCDE" */
    assert(rb_consume(&rb, 2) == 2);
    memset(out, 0, sizeof(out));
    assert(rb_read(&rb, out, 10) == 5);
    assert(memcmp(out, "ABCDE", 5) == 0);
    assert(rb_readable(&rb) == 0);

    rb_destroy(&rb);
    LOG_I("[PASS] test_wrap_around");
}

/* 测试 3: 模拟 TCP 粘包 + 半包 + 脏数据重同步 */
static void test_tcp_sticky_and_half_packet(void)
{
    ring_buffer_t rb;
    assert(rb_init(&rb, 128) == 0);

    const char *msg1 = "{\"account\":\"alice\",\"password\":\"123456\"}";
    const char *msg2 = "{\"from\":\"alice\",\"content\":\"hello rk3568\"}";

    uint8_t stream[256];
    size_t offset = 0;

    /* 故意在最前面塞 3 字节垃圾数据，测试魔数同步恢复能力 */
    stream[offset++] = 0xDE;
    stream[offset++] = 0xAD;
    stream[offset++] = 0xFF;

    /* 连续拼接两帧完整协议包（模拟 TCP 粘包） */
    offset += pack_frame(stream + offset, CMD_LOGIN_REQ, msg1);
    offset += pack_frame(stream + offset, CMD_CHATROOM_MSG, msg2);

    /* 每次只喂 7 字节进去（模拟 TCP 极度碎片化的半包到达） */
    int unpacked_count = 0;
    uint16_t cmd = 0;
    char body[256];

    for (size_t pos = 0; pos < offset; ) {
        size_t chunk = (offset - pos > 7) ? 7 : (offset - pos);
        size_t written = rb_write(&rb, stream + pos, chunk);
        assert(written == chunk);
        pos += chunk;

        /* 尽可能拆出当前缓冲区中所有完整帧 */
        int ret;
        while ((ret = try_unpack_frame(&rb, &cmd, body, sizeof(body))) != 0) {
            if (ret == 1) {
                unpacked_count++;
                LOG_D("Unpacked frame #%d: cmd=0x%02X, body=%s", unpacked_count, cmd, body);
                if (unpacked_count == 1) {
                    assert(cmd == CMD_LOGIN_REQ);
                    assert(strcmp(body, msg1) == 0);
                } else if (unpacked_count == 2) {
                    assert(cmd == CMD_CHATROOM_MSG);
                    assert(strcmp(body, msg2) == 0);
                }
            }
        }
    }

    assert(unpacked_count == 2);
    assert(rb_readable(&rb) == 0);

    rb_destroy(&rb);
    LOG_I("[PASS] test_tcp_sticky_and_half_packet");
}

int main(void)
{
    log_init(LOG_LEVEL_DEBUG, NULL);
    LOG_I("====== Phase 1 RingBuffer & Protocol 单元测试开始 ======");

    test_basic_rw();
    test_wrap_around();
    test_tcp_sticky_and_half_packet();

    LOG_I("====== 恭喜！全部测试用例通过！ ======");
    log_close();
    return 0;
}
