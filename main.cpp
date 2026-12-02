/*
经过与AI合作拆题与分析，我已经明确了本次考核的任务

我需要编写一个C++程序，这个程序需要完成以下任务：

1.打开考核程序的虚拟串口
2.读取三个信标的大致角度和光强
3.控制指针转动到指定角度
4.获取指针的实际角度和当前光强
5.根据光强计算信标的真实位置
6.找到信标位置后提交采样数据
7.重复上述操作完成三个信标的校准
8.检查三个信标的提交结果
9.发送最终确认指令通过考核

*/

#include <cstdio>       //标准输入输出，使用熟悉的printf()啥的
#include <fcntl.h>      //用来打开串口
#include <unistd.h>     //用来读写和关闭串口
#include <termios.h>    //设置串口通信参数
#include <vector>       //一个可以自动改变长度的数组
#include <chrono>       //用于计算等待响应的时间
#include <cstring>      //使用memcpy复制原始字节    memcpy(目标地址，来源地址，字节数)

int fd;     //用来保存串口编号
unsigned char seq = 0x2A;       //请求序号，从上次测试序号之后开始
float roughAngle[3];        //保存三个信标的大致角度
float speed;        //保存指针的旋转速度
unsigned short threshold;       //保存光强达标门限
unsigned short sampleID;     // 样本编号
float actualAngle;           // 指针实际角度
unsigned short light[3];     // 三路实时光强
unsigned char moving;        // 0表示停止，1表示转动中

void openSerial()
{
    //打开串口

    fd = open("/dev/pts/1", O_RDWR | O_NOCTTY);         //以可读可写的方式打开串口，不将其作为控制终端

    if (fd < 0)
    {
        printf("串口打开失败\n");
        return;
    }

    //下面是固定配置
    termios tty;
    tcgetattr(fd, &tty);
    cfmakeraw(&tty);
    cfsetispeed(&tty, B115200);
    cfsetospeed(&tty, B115200);
    tty.c_cflag &= ~(PARENB | CSTOPB | CSIZE | CRTSCTS);
    tty.c_cflag |= CS8 | CLOCAL | CREAD;
    tty.c_cc[VMIN] = 0;
    tty.c_cc[VTIME] = 0;
    tcsetattr(fd, TCSANOW, &tty);

    printf("串口打开成功\n");
}

unsigned short crc16(const unsigned char* data, int len)        //CRC16函数，固定算法
{
    //CRC校验值的规定初始值
    unsigned short crc = 0xFFFF;

    //依次处理每一个字节
    for (int i = 0; i < len; i++)
    {
        //将当前字节左移8位，再与crc异或
        crc ^= data[i] << 8;

        //对每个字节进行8轮位运算
        for (int j = 0; j < 8; j++)
        {
            //判断crc的最高位是否为1
            if (crc & 0x8000)
            {
                //左移一位，并与规定的多项式异或
                crc = (crc << 1) ^ 0x1021;
            }
            else
            {
                //最高位为0时，只进行左移
                crc <<= 1;
            }
        }
    }

    //返回最终计算出的16位校验值
    return crc;
}

std::vector<unsigned char> makeFrame(unsigned char type, unsigned char seq, const unsigned char* data, int len)
{
    //创建一个用于存放完整指令的动态数组
    std::vector<unsigned char> frame;

    //添加固定帧头
    frame.push_back(0xA5);
    frame.push_back(0x5A);

    //添加协议版本号
    frame.push_back(0x03);

    //添加指令类型
    frame.push_back(type);

    //添加请求序号
    frame.push_back(seq);

    //添加载荷长度
    frame.push_back(len);

    //依次添加载荷中的每个字节
    for (int i = 0; i < len; i++)
    {
        frame.push_back(data[i]);
    }

    //从版本号开始计算crc，不包含前两个帧头子节
    unsigned short crc = crc16(frame.data() + 2, 4 + len);

    //添加crc的低八位与高八位
    frame.push_back(crc & 0xFF);
    frame.push_back(crc >> 8);

    //返回组装完成的指令
    return frame;
}

bool takeFrame(std::vector<unsigned char>& buf,std::vector<unsigned char>& frame)
{
    // 至少有两个字节才能判断帧头
    while (buf.size() >= 2)
    {
        // 如果开头不是A5 5A，就删除第一个字节
        if (buf[0] != 0xA5 || buf[1] != 0x5A)
        {
            buf.erase(buf.begin());
            continue;
        }

        // 不足6字节，暂时无法读取LEN
        if (buf.size() < 6)
            return false;

        // 读取载荷长度
        int len = buf[5];

        // 协议版本错误或载荷长度超过64，重新寻找帧头
        if (buf[2] != 0x03 || len > 64)
        {
            buf.erase(buf.begin());
            continue;
        }

        // 计算整帧的总长度
        int total = 8 + len;

        // 数据还没有收完整，继续等待
        if (buf.size() < total)
            return false;

        // 计算正确的CRC
        unsigned short crc = crc16(buf.data() + 2, 4 + len);

        // 将收到的CRC低字节和高字节合并
        unsigned short received =
            buf[total - 2] | (buf[total - 1] << 8);

        // CRC不一致，说明数据错误，重新寻找帧头
        if (crc != received)
        {
            buf.erase(buf.begin());
            continue;
        }

        // 将完整的数据帧复制到frame中
        frame.assign(buf.begin(), buf.begin() + total);

        // 从缓冲区中删除已经提取的数据
        buf.erase(buf.begin(), buf.begin() + total);

        // 成功提取一帧
        return true;
    }

    // 暂时没有完整的数据帧
    return false;
}

std::vector<unsigned char> request(unsigned char type,const unsigned char* data,int len)
{
    // 保存接收到的数据，供多次调用使用
    static std::vector<unsigned char> buf;

    // 为本次请求分配一个序号
    unsigned char currentSeq = seq++;

    // 构造完整的请求帧
    auto frame = makeFrame(type, currentSeq, data, len);

    // 确定正常响应的TYPE
    int expected = (type == 0x30 || type == 0x40)
                   ? 0x80 : (type | 0x80);

    // 最多尝试发送三次
    for (int i = 0; i < 3; i++)
    {
        // 发送请求，重传时使用完全相同的数据
        if (write(fd, frame.data(), frame.size()) != frame.size())
            return {};

        // 记录本次发送的时间
        auto start = std::chrono::steady_clock::now();

        // 在300毫秒内不断接收响应
        while (std::chrono::steady_clock::now() - start
               < std::chrono::milliseconds(300))
        {
            // 创建临时数组，用于接收串口数据
            unsigned char temp[256];

            // 读取串口数据，n表示实际收到的字节数
            int n = read(fd, temp, sizeof(temp));

            // 如果收到数据，就追加到缓冲区
            if (n > 0)
                buf.insert(buf.end(), temp, temp + n);

            // 创建数组，用于保存提取出的完整响应
            std::vector<unsigned char> reply;

            // 不断提取缓冲区中的完整数据帧
            while (takeFrame(buf, reply))
            {
                // 序号不一致，不是本次请求的响应
                if (reply[4] != currentSeq)
                    continue;

                // 如果是状态响应，检查它对应的原始指令
                if (reply[3] == 0x80)
                {
                    if (reply[5] == 3 && reply[6] == type)
                        return reply;
                }
                // 如果是正常的数据响应，直接返回
                else if (reply[3] == expected)
                {
                    return reply;
                }
            }

            // 等待10毫秒，避免循环过快
            usleep(10000);
        }
    }

    // 多次发送仍未收到有效响应，返回空数组
    printf("请求超时\n");
    return {};
}

bool getInfo()
{
    //读取三个信标的大致角度和光强门限
    // 发送0x01指令，获取初始参数
    auto reply = request(0x01, nullptr, 0);

    // 检查响应的长度和类型是否正确
    if (reply.size() != 28 || reply[3] != 0x81)
    {
        printf("获取初始参数失败\n");
        return false;
    }

    // 读取任务编号，占2字节
    unsigned short id;
    memcpy(&id, reply.data() + 6, 2);

    // 依次读取三个信标的大致角度
    for (int i = 0; i < 3; i++)
    {
        memcpy(&roughAngle[i], reply.data() + 8 + 4 * i, 4);
    }

    // 读取指针转速，占4字节
    memcpy(&speed, reply.data() + 20, 4);

    // 读取光强门限，占2字节
    memcpy(&threshold, reply.data() + 24, 2);

    // 输出任务编号
    printf("任务编号：%u\n", (unsigned int)id);

    // 输出三个信标的大致角度
    for (int i = 0; i < 3; i++)
    {
        printf("信标%d：%.1f度\n", i + 1, roughAngle[i]);
    }

    // 输出转速和光强门限
    printf("转速：%.1f度/秒\n", speed);
    printf("光强门限：%u\n", (unsigned int)threshold);

    // 表示成功获取参数
    return true;
}

bool rotate(float angle)
{
    //控制指针转动到特定角度
    // 创建一个4字节数组，用于存放目标角度
    unsigned char data[4];

    // 将float角度的原始字节复制到数组中
    memcpy(data, &angle, 4);

    // 发送0x20旋转指令
    auto reply = request(0x20, data, 4);

    // 检查响应长度和类型是否正确
    if (reply.size() != 17 || reply[3] != 0xA0)
    {
        printf("旋转指令失败\n");
        return false;
    }

    // 输出设置的目标角度
    printf("目标角度：%.1f度\n", angle);

    // 表示旋转指令发送成功
    return true;
}

bool sample()
{
    //获取实际角度和光强
    // 发送0x02取样指令
    auto reply = request(0x02, nullptr, 0);

    // 检查响应长度和类型是否正确
    if (reply.size() != 26 || reply[3] != 0x82)
    {
        printf("取样失败\n");
        return false;
    }

    // 读取样本编号
    memcpy(&sampleID, reply.data() + 6, 2);

    // 读取指针实际角度
    memcpy(&actualAngle, reply.data() + 8, 4);

    // 依次读取三路光强
    for (int i = 0; i < 3; i++)
    {
        memcpy(&light[i], reply.data() + 16 + 2 * i, 2);
    }

    // 读取指针是否正在转动
    moving = reply[22];

    // 表示取样成功
    return true;
}

bool measureAt(float angle)
{
    // 处理小于0度的情况
    if (angle < 0)
        angle += 360;

    // 处理大于或等于360度的情况
    if (angle >= 360)
        angle -= 360;

    // 控制指针转动，失败则返回false
    if (!rotate(angle))
        return false;

    // 不断取样，直到指针停止
    do
    {
        // 等待100毫秒
        usleep(100000);

        // 获取当前测量数据，失败则返回false
        if (!sample())
            return false;

    } while (moving == 1);

    // 成功取得停止后的测量数据
    return true;
}

bool submit(int channel)
{
    // 创建10字节数组，用于保存提交的数据
    unsigned char data[10];

    // 本次只提交一条记录
    data[0] = 1;

    // 写入样本编号，占2字节
    memcpy(data + 1, &sampleID, 2);

    // 写入信标编号
    data[3] = channel;

    // 写入采样时的实际角度，占4字节
    memcpy(data + 4, &actualAngle, 4);

    // 写入对应信标的光强，占2字节
    memcpy(data + 8, &light[channel - 1], 2);

    // 发送0x30提交指令
    auto reply = request(0x30, data, 10);

    // 检查响应长度、类型、原指令和状态码
    if (reply.size() != 11 || reply[3] != 0x80 ||
        reply[6] != 0x30 || reply[7] != 0x00)
    {
        printf("样本提交失败\n");
        return false;
    }

    // 输出提交结果和当前得分
    printf("信标%d提交成功\n", channel);
    printf("当前得分：%d\n", reply[8]);

    // 表示提交成功
    return true;
}

bool calibrate(int channel)
{
    // 通道编号从1开始，数组下标从0开始
    int i = channel - 1;

    // 转到该信标的大致角度并测量
    if (!measureAt(roughAngle[i]))
        return false;

    // 保存当前实际角度
    float angle = actualAngle;

    // 根据实测光强计算与峰值的角度差
    float d = (1000 - light[i]) / 20.0f;

    // 输出粗测结果
    printf("信标%d粗测光强：%d\n", channel, light[i]);
    printf("距离峰值：%.1f度\n", d);

    // 如果当前光强已经达标，直接返回成功
    if (light[i] >= threshold)
        return true;

    // 尝试第一个可能的峰值位置
    if (!measureAt(angle - d))
        return false;

    // 如果光强达标，返回成功
    if (light[i] >= threshold)
        return true;

    // 尝试第二个可能的峰值位置
    if (!measureAt(angle + d))
        return false;

    // 返回光强是否达标
    return light[i] >= threshold;
}

//--------------------------------------

int main()
{
    // 打开串口
    openSerial();

    // 打开失败则退出
    if (fd < 0)
        return 1;

    // 获取初始参数
    if (!getInfo())
    {
        close(fd);
        return 1;
    }

    // 依次校准三个信标
    for (int i = 1; i <= 3; i++)
    {
        // 寻找达标位置
        if (!calibrate(i))
        {
            printf("信标%d校准失败\n", i);
            close(fd);
            return 1;
        }

        // 找到达标样本后立即提交
        if (!submit(i))
        {
            close(fd);
            return 1;
        }
    }

    // 发送0x03，查询考核进度
    auto reply = request(0x03, nullptr, 0);

    // 检查响应是否正确
    if (reply.size() != 22 || reply[3] != 0x83)
    {
        printf("查询进度失败\n");
        close(fd);
        return 1;
    }

    // 创建数组，保存三路已提交的最高光强
    unsigned short savedLight[3];

    // 依次读取并检查三路已提交光强
    for (int i = 0; i < 3; i++)
    {
        // 读取对应通道已提交的最高光强
        memcpy(&savedLight[i], reply.data() + 12 + 2 * i, 2);

        // 输出该通道的提交结果
        printf("信标%d留档光强：%d\n", i + 1, savedLight[i]);

        // 如果有任何一路不达标，立即退出
        if (savedLight[i] < threshold)
        {
            printf("光强未全部达标，取消最终确认\n");
            close(fd);
            return 1;
        }
    }

    // 三路全部达标，发送0x40最终确认指令
    reply = request(0x40, nullptr, 0);

    // 检查确认指令是否执行成功
    if (reply.size() == 11 && reply[3] == 0x80 &&
        reply[6] == 0x40 && reply[7] == 0x00)
    {
        printf("考核完成！\n");
        printf("最终得分：%d\n", reply[8]);
    }
    else
    {
        // 未确认成功时，不盲目再次发送确认指令
        printf("未能确认考核完成，请检查软件状态\n");
        close(fd);
        return 1;
    }

    // 关闭串口
    close(fd);

    return 0;
}