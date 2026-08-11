#include "chassis_driver.h"
#include <sys/epoll.h>
#include <sys/timerfd.h>
#include <vector>

volatile sig_atomic_t g_running = 1;
void on_signal(int) { g_running = 0; }
void setup_signals()
{
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
}

// 把 timespec 转成纳秒(int64,方便做差)
int64_t to_ns(const struct timespec& ts) {
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

ChassisDriver::ChassisDriver(const std::string &port, int baudrate)
    : sp_(port, baudrate, 8, 0, 1, 1000), parser_()
{
}

ChassisDriver::~ChassisDriver()
{
    if (epfd_ >= 0)
        close(epfd_);
    if (tfd_ >= 0)
        close(tfd_);
    // sp_ 是成员,它自己的析构会 close 串口,不用管
}

bool ChassisDriver::init() // 打开串口、建 epoll、建 timerfd、注册 —— 把所有初始化集中在这
{
    // 1.打开串口
    if (!sp_.open())
    {
        printf("open failed!\n");
        return false;
    }

    // 2.创建epoll
    epfd_ = epoll_create1(0);
    if (epfd_ < 0)
    {
        perror("epoll_create1");
        return false;
    }

    serial_src_ = {Source::SERIAL, sp_.fd(), &sp_};
    struct epoll_event ev;
    ev.events = EPOLLIN;
    ev.data.ptr = &serial_src_;
    epoll_ctl(epfd_, EPOLL_CTL_ADD, sp_.fd(), &ev);

    // 3.定时器
    tfd_ = timerfd_create(CLOCK_MONOTONIC, 0);

    struct itimerspec its;
    its.it_value.tv_sec = 1;
    its.it_value.tv_nsec = 0;
    its.it_interval.tv_sec = 1;
    its.it_interval.tv_nsec = 0;
    timerfd_settime(tfd_, 0, &its, nullptr);

    // 把timerfd加进epoll
    timer_src_ = {Source::TIMER, tfd_, nullptr};
    ev.events = EPOLLIN;
    ev.data.ptr = &timer_src_;
    epoll_ctl(epfd_, EPOLL_CTL_ADD, tfd_, &ev);

    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    last_frame_ns_ = to_ns(now); // ← 启动时初始化,避免一开机就误报

    return true;
}

void ChassisDriver::run()
{
    struct epoll_event events[10];

    while (g_running)
    {
        int n = epoll_wait(epfd_, events, 10, -1);
        if (n < 0)
        {
            if (errno == EINTR)
                continue;
            perror("epoll_wait");
            break;
        }

        for (int i = 0; i < n; ++i)
        {
            Source *src = (Source *)events[i].data.ptr;
            if (src->type == Source::SERIAL)
            {
                onSerialData();
            }
            if (src->type == Source::TIMER)
            {
                onTimer();
            }
        }
    }
    // 退出清理
    printf("shutting down...\n");
    sendStop();
    sp_.close();
    close(epfd_);
    close(tfd_);
}

void ChassisDriver::onSerialData()
{
    uint8_t buf[1024];
    ssize_t r = sp_.readRaw(buf, sizeof(buf));
    if (r > 0)
    {
        parser_.feed(buf, r); // 喂进去
        std::vector<uint8_t> frame;
        while (parser_.next(frame))
        {
            onFrame(frame); // 调用你的帧处理
        }
    }
    // r==0 EOF / r<0 错误,这里可以先不处理或打印
}

void ChassisDriver::onTimer()
{
    uint64_t expirations;
    read(tfd_, &expirations, sizeof(expirations));
    sendHeartBeat();
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    int64_t now_ns = to_ns(now);
    if (now_ns - last_frame_ns_ > 1000000000)
    {
        printf("WARN: device timeout!\n");
    }
}

void ChassisDriver::onFrame(const std::vector<uint8_t> &frame)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    last_frame_ns_ = to_ns(now); // ← 收到完整帧才刷新,这才代表设备活着

    for (const auto &i : frame)
    {
        printf("%02x ", i);
    }
    printf("\n");
}

void ChassisDriver::sendHeartBeat()
{
    // 模拟发送心跳帧
    uint8_t buf[32];
    buf[0] = 0xAA;
    buf[1] = 0x03;
    buf[2] = 0x01;
    buf[3] = 0x00;
    buf[4] = 0x0D;
    sp_.write(buf, 5);
}

void ChassisDriver::sendStop()
{
    // 模拟发送结束帧
    uint8_t buf[32];
    buf[0] = 0xAA;
    buf[1] = 0x03;
    buf[2] = 0x02;
    buf[3] = 0x00;
    buf[4] = 0x0D;
    sp_.write(buf, 5);
}