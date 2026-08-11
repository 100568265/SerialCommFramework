#pragma once

#include <cstdio>
#include <string>
#include <utility> // std::exchange
#include <cerrno>  // errno
#include <fcntl.h>
#include <unistd.h>
#include <termios.h>
#include <poll.h>
#include <cstdint>
#include <string.h>
#include <csignal>
#include <cstring>

class SerialPort
{
public:
    // 构造只存参数，不 open —— open 单独调，能返回成功失败、能重连
    SerialPort(std::string port, int baudrate, int data_bit,
               int parity, int stop_bit, int timeout_ms)
        : port_(std::move(port)), baudrate_(baudrate), data_bit_(data_bit), parity_(parity), stop_bit_(stop_bit), timeout_ms_(timeout_ms) {}

    ~SerialPort() { close(); }

    // 禁止拷贝
    SerialPort(const SerialPort &) = delete;
    SerialPort &operator=(const SerialPort &) = delete;

    // 手写移动：把 fd 偷过来，源置 -1
    SerialPort(SerialPort &&other) noexcept
        : fd_(std::exchange(other.fd_, -1)), port_(std::move(other.port_)), baudrate_(other.baudrate_), data_bit_(other.data_bit_), parity_(other.parity_), stop_bit_(other.stop_bit_), timeout_ms_(other.timeout_ms_) {}

    SerialPort &operator=(SerialPort &&other) noexcept
    {
        if (this != &other)
        {
            close();                            // 先关自己当前持有的
            fd_ = std::exchange(other.fd_, -1); // 再接管对方的
            port_ = std::move(other.port_);
            baudrate_ = other.baudrate_;
            data_bit_ = other.data_bit_;
            parity_ = other.parity_;
            stop_bit_ = other.stop_bit_;
            timeout_ms_ = other.timeout_ms_;
        }
        return *this;
    }

    bool open()
    {
        fd_ = ::open(port_.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
        if (fd_ < 0)
        {
            printf("open %s failed: %s\n", port_.c_str(), strerror(errno)); // ← 加这句
            return false;
        }

        struct termios tty;
        if (tcgetattr(fd_, &tty) != 0)
        { // ← 查返回值
            close();
            return false;
        }

        cfmakeraw(&tty); // ← 先 cfmakeraw 打底，再定制

        speed_t speed;
        switch (baudrate_)
        {
        case 9600:
            speed = B9600;
            break;
        case 115200:
            speed = B115200;
            break;
        default:
            close();
            return false; // ← 不支持的波特率直接失败，别默默改成115200
        }
        cfsetispeed(&tty, speed);
        cfsetospeed(&tty, speed);

        tty.c_cflag &= ~CSIZE;
        switch (data_bit_)
        {
        case 8:
            tty.c_cflag |= CS8;
            break;
        case 7:
            tty.c_cflag |= CS7;
            break;
        default:
            close();
            return false;
        }

        switch (parity_)
        { // 0 = 无校验
        case 0:
            tty.c_cflag &= ~PARENB;
            break;
        default:
            close();
            return false;
        }

        switch (stop_bit_)
        { // 1 = 1个停止位
        case 1:
            tty.c_cflag &= ~CSTOPB;
            break;
        default:
            close();
            return false;
        }

        tty.c_cflag &= ~CRTSCTS;       // 关硬件流控
        tty.c_cflag |= CREAD | CLOCAL; // 允许接收 + 忽略调制解调器线
        tty.c_cc[VMIN] = 0;            // ← 非阻塞，配合 poll
        tty.c_cc[VTIME] = 0;

        if (tcsetattr(fd_, TCSANOW, &tty) != 0)
        { // ← 查返回值
            close();
            return false;
        }
        return true;
    }

    // 带超时的读：有数据立刻返回，超时返回 0
    ssize_t read(uint8_t *buf, size_t len)
    {
        struct pollfd pfd{fd_, POLLIN, 0};
        int ret = poll(&pfd, 1, timeout_ms_);

        if (ret < 0)
        {
            if (errno == EINTR)
                return -2; // ← 被信号打断,返回特殊值"被中断",不重试
            return -1;     // 真错误
        }
        if (ret == 0)
            return 0; // 超时
        if (!(pfd.revents & POLLIN))
            return -1;

        ssize_t n;
        do
        {
            n = ::read(fd_, buf, len);
        } while (n < 0 && errno == EINTR); // read 这步的 EINTR 还是可以重试(read不阻塞)
        return n;
    }

    ssize_t readRaw(uint8_t *buf, size_t len){
        ssize_t n;
        do{
            n = ::read(fd_, buf, len);
        } while(n < 0 && errno == EINTR);
        return n;   // >0 数据 / 0 EOF / -1(看 errno:EAGAIN=暂时没了, 其他=错误)
    }

    // 写满：循环直到全部写出
    ssize_t write(const uint8_t *buf, size_t len)
    {
        size_t total = 0;
        while (total < len)
        {
            ssize_t n = ::write(fd_, buf + total, len - total);
            if (n < 0)
            {
                if (errno == EINTR)
                    continue;
                return -1;
            }
            total += n;
        }
        return total;
    }

    void close()
    {
        if (fd_ >= 0)
        {
            ::close(fd_);
            fd_ = -1;
        }
    }

    bool is_open() const { return fd_ >= 0; }

    // 还要暴露 fd,这样才能把它 ADD 进 epoll
    int fd() const { return fd_; }

private:
    int fd_ = -1;
    std::string port_;
    int baudrate_;
    int data_bit_;
    int parity_;
    int stop_bit_;
    int timeout_ms_;
};
