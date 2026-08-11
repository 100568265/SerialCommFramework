#pragma once

#include <cstdint>
#include <string>
#include <fcntl.h>
#include <unistd.h>
#include <termios.h>
#include <cerrno>
#include <string.h>
#include <sys/ioctl.h>
#include <linux/i2c-dev.h> // I2C_SLAVE、I2C_RDWR 都在这
#include <utility>         // std::exchange

class I2CDevice
{
public:
    I2CDevice(std::string bus)
        : bus_(std::move(bus)) {}

    I2CDevice(const I2CDevice &) = delete;
    I2CDevice &operator=(const I2CDevice &) = delete;

    // 手写移动：把 fd 偷过来，源置 -1
    I2CDevice(I2CDevice &&other) noexcept
        : fd_(std::exchange(other.fd_, -1)), bus_(std::move(other.bus_)) {}

    I2CDevice &operator=(I2CDevice &&other) noexcept
    {
        if (this != &other)
        {
            close();                            // 先关自己当前持有的
            fd_ = std::exchange(other.fd_, -1); // 再接管对方的
            bus_ = std::move(other.bus_);
        }
        return *this;
    }

    bool open(uint8_t addr)
    {
        fd_ = ::open(bus_.c_str(), O_RDWR);
        if (fd_ < 0)
        {
            printf("open %s failed: %s\n", bus_.c_str(), strerror(errno)); // ← 加这句
            return false;
        }

        if (ioctl(fd_, I2C_SLAVE, addr) < 0)
        { // ← 查返回值
            printf("ioctl I2C_SLAVE 0x%02X failed: %s\n", addr, strerror(errno));
            close();
            return false;
        }
        return true;
    }

    void close()
    {
        if (fd_ >= 0)
        {
            ::close(fd_);
            fd_ = -1;
        }
    }

    // 通用寄存器读写(为 0x2B、SPI、将来的传感器准备):
    //   uint8_t readReg(uint8_t reg)              // 先 write 寄存器号,再 read 1 字节
    //   bool    writeReg(uint8_t reg, uint8_t v)  // write {reg, v} 两字节
    //   bool    readRegs(uint8_t reg, uint8_t* buf, size_t len)  // 连续读(自动递增)
    bool writeReg(uint8_t reg, uint8_t val)
    {
        uint8_t buf[2] = {reg, val};
        ssize_t ret = write(buf, sizeof(buf));
        if (ret > 0)
            return true;
        return false;
    }

    // OLED 命令:控制字节 0x00 打头
    bool writeCmd(const uint8_t *cmds, size_t n)
    {
        uint8_t buf[64]; // 小缓冲,够发初始化序列
        if (n + 1 > sizeof(buf))
            return false;
        buf[0] = 0x00; // 控制字节:后面是命令
        memcpy(buf + 1, cmds, n);
        return write(buf, n + 1) > 0;
    }

    bool writeData(const uint8_t *data, size_t n)
    {
        uint8_t buf[129]; // 0x40 + 最多128字节
        if (n + 1 > sizeof(buf))
            return false;
        buf[0] = 0x40; // 控制字节:后面是显存数据
        memcpy(buf + 1, data, n);
        return write(buf, n + 1) > 0;
    }

private:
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

    int fd_ = -1;
    std::string bus_;
};