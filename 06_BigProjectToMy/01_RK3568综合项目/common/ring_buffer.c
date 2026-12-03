/**
 * @file    ring_buffer.c
 * @brief   字节流环形缓冲区核心实现
 * @details 读写操作在跨越缓冲区数组物理尾边界时自动拆分为两段连续内存拷贝，保证线性视角下的 FIFO 语义。
 */

#include "ring_buffer.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* RB_MIN: 取两个无符号长度值的较小者 */
#define RB_MIN(a, b) ((a) < (b) ? (a) : (b))

/**
 * @brief  初始化环形缓冲区并申请连续堆空间
 * @param  rb        目标环形缓冲区指针
 * @param  capacity  期望分配的缓冲区字节数
 * @return 0 成功，-1 参数非法或 malloc 失败
 */
int rb_init(ring_buffer_t *rb, size_t capacity)
{
    if (!rb || capacity == 0) {
        return -1;
    }
    rb->buf = (uint8_t *)malloc(capacity);
    if (!rb->buf) {
        return -1;
    }
    rb->capacity = capacity;
    rb->head     = 0;
    rb->tail     = 0;
    rb->size     = 0;
    return 0;
}

/**
 * @brief  释放环形缓冲区底层内存并清零控制字段
 * @param  rb  目标环形缓冲区指针
 */
void rb_destroy(ring_buffer_t *rb)
{
    if (!rb) {
        return;
    }
    free(rb->buf);
    rb->buf      = NULL;
    rb->capacity = 0;
    rb->head     = 0;
    rb->tail     = 0;
    rb->size     = 0;
}

/**
 * @brief  重置读写游标与有效长度以清空缓冲区内容
 * @param  rb  目标环形缓冲区指针
 */
void rb_reset(ring_buffer_t *rb)
{
    if (!rb) {
        return;
    }
    rb->head = 0;
    rb->tail = 0;
    rb->size = 0;
}

/**
 * @brief  获取当前有效可读字节数
 * @param  rb  环形缓冲区只读指针
 * @return 有效可读字节数
 */
size_t rb_readable(const ring_buffer_t *rb)
{
    return rb ? rb->size : 0;
}

/**
 * @brief  获取当前剩余可写字节数
 * @param  rb  环形缓冲区只读指针
 * @return 剩余可写字节数
 */
size_t rb_writable(const ring_buffer_t *rb)
{
    return rb ? (rb->capacity - rb->size) : 0;
}

/**
 * @brief  向环形缓冲区尾部写入字节流，跨尾边界时自动绕回数组头部完成两段拷贝
 * @param  rb    目标环形缓冲区指针
 * @param  data  源数据指针
 * @param  len   期望写入字节数
 * @return 实际写入的字节数（不超过剩余可写空间）
 */
size_t rb_write(ring_buffer_t *rb, const void *data, size_t len)
{
    if (!rb || !rb->buf || !data || len == 0) {
        return 0;
    }

    size_t to_write; /* to_write: 本次受剩余空间限制后实际写入的字节数 */
    if((to_write = RB_MIN(len, rb_writable(rb))) == 0)
        return 0;

    const uint8_t *src = (const uint8_t*)data; /* src: 按字节寻址的源数据指针 */

    /* 第一段写入从 tail 到物理数组末尾的连续空闲区 */
    size_t first_part = RB_MIN(to_write, rb->capacity - rb->tail); /* first_part: 数组尾部连续可写段长度 */
    memcpy(rb->buf + rb->tail, src, first_part);

    /* 若待写数据跨越物理数组末尾，则绕回 buf[0] 写入剩余部分 */
    size_t second_part = to_write - first_part; /* second_part: 绕回数组头部后需写入的剩余字节数 */
    if(second_part > 0)
        memcpy(rb->buf, src + first_part, second_part);

    rb->tail = (rb->tail + to_write) % rb->capacity;
    rb->size += to_write;

    return to_write;
}

/**
 * @brief  从环形缓冲区头部无破坏预读数据，不推进读指针也不减少有效长度
 * @param  rb   环形缓冲区只读指针
 * @param  out  输出缓冲区指针
 * @param  len  期望预读字节数
 * @return 实际拷贝出的字节数
 */
size_t rb_peek(const ring_buffer_t *rb, void *out, size_t len)
{
    if (!rb || !rb->buf || !out || len == 0) {
        return 0;
    }

    size_t to_peek; /* to_peek: 本次受当前可读长度限制后的实际预读字节数 */
    if((to_peek = RB_MIN(len, rb_readable(rb)))== 0) {
        return 0;
    }

    uint8_t *dst = (uint8_t *)out; /* dst: 按字节寻址的输出缓冲区指针 */

    /* 第一段读取从 head 到物理数组末尾的连续有效数据 */
    size_t first_part = RB_MIN(to_peek, rb->capacity - rb->head); /* first_part: 数组尾部连续可读段长度 */
    memcpy(dst, rb->buf + rb->head, first_part);

    /* 若预读范围跨越物理数组末尾，则从 buf[0] 续读第二段 */
    size_t second_part = to_peek - first_part; /* second_part: 绕回数组头部后需续读的字节数 */
    if(second_part > 0)
        memcpy(dst + first_part, rb->buf, second_part);

    return to_peek;
}

/**
 * @brief  从缓冲区头部消费指定长度字节，前移读指针并更新有效数据量
 * @param  rb   目标环形缓冲区指针
 * @param  len  期望消费字节数
 * @return 实际消费的字节数
 */
size_t rb_consume(ring_buffer_t *rb, size_t len)
{
    if (!rb || !rb->buf || len == 0) {
        return 0;
    }

    size_t to_consume = RB_MIN(len, rb_readable(rb)); /* to_consume: 本次实际可消费的字节数 */

    rb->head = (rb->head + to_consume) % rb->capacity;
    rb->size -= to_consume;

    return to_consume;
}

/**
 * @brief  从缓冲区头部读取数据至 out 并将其移出缓冲区
 * @param  rb   目标环形缓冲区指针
 * @param  out  输出数据接收缓冲区指针
 * @param  len  期望读取字节数
 * @return 实际读取并消费的字节数
 */
size_t rb_read(ring_buffer_t *rb, void *out, size_t len)
{
    size_t peek = rb_peek(rb, out, len); /* peek: 成功拷贝到输出缓冲区的字节数 */
    return rb_consume(rb, peek);
}
