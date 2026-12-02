#include <stdio.h>
#include <fcntl.h>      //用来打开串口
#include <unistd.h>     //关闭串口，发送和接收数据
#include <stdint.h>
#include <string.h>     //使用memcpy复制数据送去处理
#include <poll.h>

int chuankoubianhao;
uint8_t qingqiuxuhao = 1;
uint16_t yangbenbianhao;
float shijijiaodu;
uint16_t guangqiang1, guangqiang2, guangqiang3;
uint8_t zhuandong;

uint16_t jisuanCRC(uint8_t *data, int len)      //照搬说明里的crc计算方式，暂时还不太理解，该函数由ai编写，反正函数最后返回crc，先学下一步了
{
    uint16_t crc = 0xFFFF;
    for(int i = 0 ; i < len ; i++)
    {
        crc ^= data[i] << 8;
        for(int j = 0 ; j < 8 ; j++)
        {
            if(crc & 0x8000)
            {
                crc = (crc << 1) ^ 0x1021;
            }
            else
            {
                crc <<= 1;
            }
        }
    }
    return crc;
}

int xuanzhuan(float jiaodu)    
{
    uint8_t zhilingframe[12];
    qingqiuxuhao++;

    zhilingframe[0] = 0xA5;
    zhilingframe[1] = 0x5A;
    zhilingframe[2] = 0x03;
    zhilingframe[3] = 0x20;     //旋转指令
    zhilingframe[4] = qingqiuxuhao;
    zhilingframe[5] = 0x04;

    memcpy(&zhilingframe[6], &jiaodu, 4);

    uint16_t crc2 = jisuanCRC(&zhilingframe[2], 8);

    zhilingframe[10] = crc2 & 0xFF;
    zhilingframe[11] = crc2 >> 8;

    int fasongzijieshu = write(chuankoubianhao, zhilingframe, 12);

    if(fasongzijieshu != 12)
        return 0;
    
    uint8_t reply2[17];
    int n2 = 0;

    struct pollfd p = {chuankoubianhao, POLLIN, 0};

    int chongfa = 0;

    while(n2 < 17)
    {
        if(poll(&p, 1,1000) == 0)
        {
            if(n2 != 0 || chongfa >= 3)
                return 0;

            printf("应答超时，重新发送\n");
            write(chuankoubianhao, zhilingframe, 12);
            chongfa++;
            continue;
        }

        int n = read(chuankoubianhao, reply2 + n2, 17 - n2);

        n2 += n;
    }

    printf("旋转指令应答：%d个字节\n", n2);

    return 1;
}

int caiyang()      
{
    uint8_t caiyangframe[8];

    qingqiuxuhao++;

    caiyangframe[0] = 0xA5;
    caiyangframe[1] = 0x5A;
    caiyangframe[2] = 0x03;
    caiyangframe[3] = 0x02;
    caiyangframe[4] = qingqiuxuhao;
    caiyangframe[5] = 0x00;

    uint16_t crc3 = jisuanCRC(&caiyangframe[2],4);

    caiyangframe[6] = crc3 & 0xFF;      
    caiyangframe[7] = crc3 >> 8;    

    int fasongzijieshu = write(chuankoubianhao, caiyangframe, 8);

    if(fasongzijieshu != 8)
        return 0;

    uint8_t reply3[26];
    int n3 = 0;

    struct pollfd p = {chuankoubianhao, POLLIN, 0};
    int chongfa = 0;

    while(n3 < 26)
    {
        if(poll(&p, 1, 1000) == 0)
        {
            if(n3 != 0 || chongfa >= 3)
                return 0;

            write(chuankoubianhao, caiyangframe, 8);
            printf("采样应答超时，重新发送\n");
            chongfa++;
            continue;
        }

        int m = read(chuankoubianhao, reply3 + n3, 26 - n3);

        if(m <= 0)
            return 0;

        n3 += m;
    }

    printf("采样应答：%d个字节\n", n3);

    memcpy(&yangbenbianhao, &reply3[6], 2);
    memcpy(&shijijiaodu, &reply3[8], 4);

    memcpy(&guangqiang1, &reply3[16], 2);
    memcpy(&guangqiang2, &reply3[18], 2);
    memcpy(&guangqiang3, &reply3[20], 2);
    zhuandong = reply3[22];

    return 1;
}

void tijiao(uint8_t xinbiao, uint16_t guangqiang)     
{
    uint8_t tijiaoframe[18];

    qingqiuxuhao++;

    tijiaoframe[0] = 0xA5;
    tijiaoframe[1] = 0x5A;
    tijiaoframe[2] = 0x03;
    tijiaoframe[3] = 0x30;
    tijiaoframe[4] = qingqiuxuhao;
    tijiaoframe[5] = 0x0A;

    tijiaoframe[6] = 1;

    memcpy(&tijiaoframe[7], &yangbenbianhao, 2);

    tijiaoframe[9] = xinbiao;

    memcpy(&tijiaoframe[10], &shijijiaodu, 4);
    memcpy(&tijiaoframe[14], &guangqiang, 2);

    uint16_t crc = jisuanCRC(&tijiaoframe[2], 14);

    tijiaoframe[17] = crc >> 8;
    tijiaoframe[16] = crc & 0xFF;

    write(chuankoubianhao, tijiaoframe, 18);

    uint8_t reply4[11];
    int n4 = 0;

    while(n4 < 11)
    {
        int m = read(chuankoubianhao, reply4 + n4 , 11 - n4);
        n4 += m;
    }
}

int main(void)
{
    chuankoubianhao = open("/dev/pts/5", O_RDWR | O_NOCTTY);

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

    uint16_t crc = jisuanCRC(&frame[2],4);

    frame[6] = crc & 0xFF;  //low8     
    frame[7] = crc >> 8;    //high8

    for (int i = 0; i < 8; i++)
    {
        printf("%02X ", frame[i]);
    }

    printf("\n");

    int fasongzijieshu = write(chuankoubianhao, frame, 8);
    //向指定串口编号发送frame里的数据，发送8个字节，返回实际发送的字节数

    if(fasongzijieshu == 8)
    {
        printf("请求发送成功\n");
    }
    else
    {
        printf("请求发送失败\n");
    }
    
    //刚刚收到了程序应答原帧　A5 5A 03 81 01 14 21 20 33 33 21 43 9A 99 AF 42 66 66 73 43 00 00 70 42 C0 03 6B D6
    uint8_t reply[28];

    int n = 0;

    while(n < 28)
    {
        int m = read(chuankoubianhao, reply + n , 28 - n);
        n+=m;
    }

    printf("接收到%d个字节\n",n);

    float jiaodu1, jiaodu2, jiaodu3, zhuansu;
    uint16_t guangqiangyaoqiu;

    if(n == 28)
    {
        memcpy(&jiaodu1, &reply[8], 4);
        printf("信标1粗测角度:%.1f\n", jiaodu1);
        memcpy(&jiaodu2, &reply[12], 4);
        printf("信标2粗测角度:%.1f\n", jiaodu2);
        memcpy(&jiaodu3, &reply[16], 4);
        printf("信标3粗测角度:%.1f\n", jiaodu3);
        memcpy(&zhuansu, &reply[20], 4);
        printf("转速:%.1f\n", zhuansu);
        memcpy(&guangqiangyaoqiu, &reply[24], 2);
        printf("光强要求:%u\n", guangqiangyaoqiu);

        int jieguo = xuanzhuan(jiaodu1);

        if(jieguo == 1)
        {
            printf("旋转指令发送成功\n");
        }
        else
        {
            printf("旋转指令发送失败\n");
        }

        sleep(4);

        int jieguo2 = caiyang();

        if(jieguo2 == 1)
        {
            printf("样本编号：%u\n",yangbenbianhao);
            printf("实际角度：%.1f\n",shijijiaodu);
            printf("光强1：%u\n",guangqiang1);
            printf("光强2：%u\n",guangqiang2);
            printf("光强3：%u\n",guangqiang3);
            printf("转动：%u\n",zhuandong);

            float piancha = (1000 - guangqiang1) / 20.0f;

            float mubiao1 = shijijiaodu - piancha;
            float mubiao2 = shijijiaodu + piancha;

            xuanzhuan(mubiao1);

            sleep(4);

            int jieguo3 = caiyang();

            if(jieguo3 == 1)
            {
                printf("新角度%.1f,新光强%u\n",shijijiaodu,guangqiang1);

                if (guangqiang1 >= guangqiangyaoqiu)
                {
                    printf("ok\n");
                    tijiao(1, guangqiang1);
                }
                else
                {
                    printf("damn\n");
                    xuanzhuan(mubiao2);
                    sleep(2);

                    if (caiyang() == 1)
                    {
                        printf("新角度%.1f,新光强%u\n",shijijiaodu,guangqiang1);

                        if (guangqiang1 >= guangqiangyaoqiu)
                        {
                            printf("ok\n");
                            tijiao(1, guangqiang1);
                        }
                        else
                            printf("damn\n");
                    }
                }
            }

            xuanzhuan(jiaodu2);
            sleep(4);

            int jieguo4 = caiyang();

            if(jieguo4 == 1)
            {
                float piancha = (1000 - guangqiang2) / 20.0f;

                float mubiao1 = shijijiaodu - piancha;
                float mubiao2 = shijijiaodu + piancha;

                xuanzhuan(mubiao1);
                sleep(2);

                if (caiyang() == 1)
                {
                    printf("新角度%.1f,新光强%u\n", shijijiaodu, guangqiang2);

                    if (guangqiang2 >= guangqiangyaoqiu && zhuandong == 0)
                    {
                        printf("ok\n");
                        tijiao(2, guangqiang2);
                    }
                    else
                    {
                        xuanzhuan(mubiao2);
                        sleep(2);

                        if (caiyang() == 1)
                        {
                            printf("新角度%.1f,新光强%u\n", shijijiaodu, guangqiang2);

                            if (guangqiang2 >= guangqiangyaoqiu && zhuandong == 0)
                            {
                                printf("ok\n");
                                tijiao(2, guangqiang2);
                            }
                            else
                                printf("damn\n");
                        }
                    }
                }
            }

            xuanzhuan(jiaodu3);
            sleep(4);

            int jieguo5 = caiyang();

            if(jieguo5 == 1)
            {
                float piancha = (1000 - guangqiang3) / 20.0f;

                float mubiao1 = shijijiaodu - piancha;
                float mubiao2 = shijijiaodu + piancha;

                xuanzhuan(mubiao1);
                sleep(2);

                if (caiyang() == 1)
                {
                    printf("新角度%.1f,新光强%u\n", shijijiaodu, guangqiang3);

                    if (guangqiang3 >= guangqiangyaoqiu && zhuandong == 0)
                    {
                        printf("ok\n");
                        tijiao(3, guangqiang3);
                    }
                    else
                    {
                        xuanzhuan(mubiao2);
                        sleep(2);

                        if (caiyang() == 1)
                        {
                            printf("新角度%.1f,新光强%u\n", shijijiaodu, guangqiang3);

                            if (guangqiang3 >= guangqiangyaoqiu && zhuandong == 0)
                            {
                                printf("ok\n");
                                tijiao(3, guangqiang3);
                            }
                            else
                                printf("damn\n");
                        }
                    }
                }
            }
        }
    }

    frame[3] = 0x03;
    qingqiuxuhao++;
    frame[4] = qingqiuxuhao;

    crc = jisuanCRC(&frame[2], 4);
    frame[6] = crc & 0xFF;
    frame[7] = crc >> 8;

    write(chuankoubianhao, frame, 8);

    n = 0;
    while(n < 22)
    {
        int m = read(chuankoubianhao, reply + n , 22 - n);
        n+=m;
    }

    printf("当前得分：%u\n", reply[18]);

    frame[3] = 0x40;
    qingqiuxuhao++;
    frame[4] = qingqiuxuhao;

    crc = jisuanCRC(&frame[2], 4);
    frame[6] = crc & 0xFF;
    frame[7] = crc >> 8;

    write(chuankoubianhao, frame, 8);

    close(chuankoubianhao);

    return 0;
}