# 航班管理系统 构建脚本
#   make        编译
#   make run    编译并运行
#   make asan   带 AddressSanitizer 编译，用于查内存错误
#   make clear  清理构建产物

CC      = gcc
CFLAGS  = -Iinc -Wall -Wextra -g
TARGET  = flight
SRCS    = $(wildcard src/*.c)
OBJS    = $(SRCS:.c=.o)
HDRS    = $(wildcard inc/*.h)

$(TARGET): $(OBJS)
	$(CC) $(OBJS) -o $(TARGET)

# 任意头文件变动都重编所有 .o，避免改了结构体却用到旧的 .o
%.o: %.c $(HDRS)
	$(CC) $(CFLAGS) -c $< -o $@

.PHONY: run asan clear
run: $(TARGET)
	./$(TARGET)

asan:
	$(CC) $(SRCS) $(CFLAGS) -fsanitize=address -o $(TARGET)_asan

clear:
	rm -f $(OBJS) $(TARGET) $(TARGET)_asan
