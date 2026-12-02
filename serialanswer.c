#include <stdio.h>
#include <fcntl.h>      //用来打开串口
#include <unistd.h>     //关闭串口，发送和接收数据
#include <stdint.h>

int chuankoubianhao;
uint8_t qingqiuxuhao = 1;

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

    uint8_t frame[8];
    frame[0] = 0xA5;
    frame[1] = 0x5A;    //两个固定帧头
    frame[2] = 0x03;    //固定协议
    frame[3] = 0x01;    //获取初始参数
    frame[4] = qingqiuxuhao;
    frame[5] = 0x00;    //载荷长度
    frame[6] = 0;       
    frame[7] = 0;       //最后两位是crc还没算

    for (int i = 0; i < 8; i++)
    {
        printf("%02X ", frame[i]);
    }

    printf("\n");

    close(chuankoubianhao);

    return 0;
}