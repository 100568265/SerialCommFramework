#pragma once

#include "frame_parser.h"
#include "serial_port.h"
#include <sys/epoll.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstdio>
#include <cstring>
#include <cerrno>
#include <cstdint>
#include <csignal>
#include <sys/timerfd.h>
#include <time.h>

// ── 改成声明(不在 .h 里定义)──
extern volatile sig_atomic_t g_running;   // extern:只声明,说"别处有定义"
void on_signal(int);                       // 函数声明:只有原型,没有 {}
void setup_signals();
int64_t to_ns(const struct timespec& ts);

struct Source
{
    enum Type
    {
        SERIAL,
        TIMER
    } type;
    int fd;
    SerialPort *sp = nullptr; // 如果是串口,指向对象;定时器就 nullptr
};



class ChassisDriver{
public:
    ChassisDriver(const std::string& port, int baudrate);
    ~ChassisDriver();

    bool init();            // 打开串口、建 epoll、建 timerfd、注册 —— 把所有初始化集中在这
    void run();             // 主事件循环(while g_running)

private:
    void onSerialData();                                // 串口就绪时调:readRaw → parser.feed → 取帧 → 处理
    void onTimer();                                     // 定时器到期时调:发心跳 + 查超时
    void onFrame(const std::vector<uint8_t>& frame);    // 处理一个完整帧
    void sendHeartBeat();                               // 发一帧心跳给设备
    void sendStop();                                    // 发停止帧(退出时用)

    SerialPort sp_;
    FrameParser parser_;
    int epfd_ = -1;
    int tfd_ = -1;
    Source serial_src_, timer_src_;                     // 注意生命周期:作为成员,活得和驱动一样久
    int64_t last_frame_ns_ = 0;                          // 上次收到帧的时刻(用单调时钟,查超时用)
};