#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>

int main(int argc,char **argv)
{
	int fd = open("Test.txt",O_RDWR); //文件内容：hello world
	if(fd == -1)
	{
		printf("open file error\n");
		return -1;
	}
	//基于文件开头向后偏移5个字节
	int ret = lseek(fd,-5,SEEK_SET);
	printf("ret:%d\n",ret);
	//字符串123 会直接从光标5的位置直接写入，会覆盖原来的数据
	write(fd,"123",3); 

    char buf[100] = {0};
    read(fd, buf, sizeof(buf));
    printf("%s\n", buf);
	
	close(fd);
}