#include <stdio.h>
#include <fcntl.h>      //用来打开串口
#include <unistd.h>     //关闭串口，发送和接收数据

int chuankoubianhao;

int main(void)
{
    chuankoubianhao = open("/dev/pts/4", O_RDWR | O_NOCTTY);

    if(chuankoubianhao == -1)
    {
        printf("串口打开失败\n");
        return 1;
    }
    else
    {
        printf("串口打开成功,编号为%d\n",chuankoubianhao);
    }

    close(chuankoubianhao);

    return 0;
}