/**
 * @file    ring_buffer.h
 * @brief   面向 TCP 字节流拆包的通用环形缓冲区接口定义
 * @details 通过显式维护有效长度 size 消除空满判别歧义，支持无破坏预读（peek）与分段消费，用于处理粘包与半包。
 */

#ifndef __RING_BUFFER_H__
#define __RING_BUFFER_H__

#include <stddef.h>
#include <stdint.h>

/**
 * @brief 字节流环形缓冲区控制结构体
 */
typedef struct {
    uint8_t *buf;      /* buf     : 底层连续堆内存起始地址 */
    size_t   capacity; /* capacity: 缓冲区总容量（字节） */
    size_t   head;     /* head    : 读指针偏移，取值范围 [0, capacity) */
    size_t   tail;     /* tail    : 写指针偏移，取值范围 [0, capacity) */
    size_t   size;     /* size    : 当前有效可读字节数，取值范围 [0, capacity] */
} ring_buffer_t;

/**
 * @brief  初始化环形缓冲区并分配指定容量的底层存储空间
 * @param  rb        目标环形缓冲区控制结构指针
 * @param  capacity  缓冲区总容量（字节，必须大于 0）
 * @return 0 成功，-1 参数非法或内存分配失败
 */
int rb_init(ring_buffer_t *rb, size_t capacity);

/**
 * @brief  释放环形缓冲区底层堆内存并重置所有状态字段
 * @param  rb  目标环形缓冲区指针
 */
void rb_destroy(ring_buffer_t *rb);

/**
 * @brief  逻辑清空缓冲区数据，保留已分配内存以便复用
 * @param  rb  目标环形缓冲区指针
 */
void rb_reset(ring_buffer_t *rb);

/**
 * @brief  查询缓冲区当前有效可读字节数
 * @param  rb  环形缓冲区只读指针
 * @return 当前可读字节数，rb 为 NULL 时返回 0
 */
size_t rb_readable(const ring_buffer_t *rb);

/**
 * @brief  查询缓冲区当前剩余可写字节数
 * @param  rb  环形缓冲区只读指针
 * @return 当前剩余可写字节数，rb 为 NULL 时返回 0
 */
size_t rb_writable(const ring_buffer_t *rb);

/**
 * @brief  向缓冲区尾部追加写入数据，空间不足时仅写入可用容量而不覆盖未读数据
 * @param  rb    目标环形缓冲区指针
 * @param  data  待写入源数据指针
 * @param  len   期望写入字节数
 * @return 实际写入的字节数
 */
size_t rb_write(ring_buffer_t *rb, const void *data, size_t len);

/**
 * @brief  从缓冲区头部预读数据到输出缓冲，不修改读指针 head 与有效长度 size
 * @param  rb   环形缓冲区只读指针
 * @param  out  输出数据接收缓冲区指针
 * @param  len  期望预读字节数
 * @return 实际拷贝出的字节数
 */
size_t rb_peek(const ring_buffer_t *rb, void *out, size_t len);

/**
 * @brief  消费并丢弃缓冲区头部指定长度字节，前移读指针 head 并扣减有效长度 size
 * @param  rb   目标环形缓冲区指针
 * @param  len  期望消费字节数
 * @return 实际消费的字节数
 */
size_t rb_consume(ring_buffer_t *rb, size_t len);

/**
 * @brief  从缓冲区头部读取数据到输出缓冲并同步移除已读字节
 * @param  rb   目标环形缓冲区指针
 * @param  out  输出数据接收缓冲区指针
 * @param  len  期望读取字节数
 * @return 实际读取并移除的字节数
 */
size_t rb_read(ring_buffer_t *rb, void *out, size_t len);

#endif /* __RING_BUFFER_H__ */
