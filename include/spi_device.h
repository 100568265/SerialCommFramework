#pragma once
#include <string>
#include <utility>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/spi/spidev.h>

class SpiDevice {
public:
    SpiDevice(std::string dev, uint8_t mode = SPI_MODE_0,
              uint8_t bits = 8, uint32_t speed = 500000)
        : dev_(std::move(dev)), mode_(mode), bits_(bits), speed_(speed) {}

    ~SpiDevice() { close(); }

    SpiDevice(const SpiDevice&) = delete;
    SpiDevice& operator=(const SpiDevice&) = delete;

    SpiDevice(SpiDevice&& o) noexcept
        : fd_(std::exchange(o.fd_, -1)), dev_(std::move(o.dev_))
        , mode_(o.mode_), bits_(o.bits_), speed_(o.speed_) {}

    SpiDevice& operator=(SpiDevice&& o) noexcept {
        if (this != &o) {
            close();
            fd_ = std::exchange(o.fd_, -1);
            dev_ = std::move(o.dev_);
            mode_ = o.mode_; bits_ = o.bits_; speed_ = o.speed_;
        }
        return *this;
    }

    bool open() {
        fd_ = ::open(dev_.c_str(), O_RDWR);
        if (fd_ < 0) {
            printf("open %s failed: %s\n", dev_.c_str(), strerror(errno));
            return false;
        }
        // 三个配置 ioctl,每个都查返回值
        if (ioctl(fd_, SPI_IOC_WR_MODE, &mode_) < 0)          { perror("WR_MODE");  close(); return false; }
        if (ioctl(fd_, SPI_IOC_WR_BITS_PER_WORD, &bits_) < 0) { perror("WR_BITS");  close(); return false; }
        if (ioctl(fd_, SPI_IOC_WR_MAX_SPEED_HZ, &speed_) < 0) { perror("WR_SPEED"); close(); return false; }
        return true;
    }

    // ★今天的核心:全双工传输,收发等长,一次完成
    bool transfer(const uint8_t* tx, uint8_t* rx, size_t len) {
        struct spi_ioc_transfer tr;
        memset(&tr, 0, sizeof(tr));             // 必须清零!很多字段不填要为0
        tr.tx_buf = (unsigned long)tx;          // 发送缓冲地址(提示:指针要转成 unsigned long)
        tr.rx_buf = (unsigned long)rx;          // 接收缓冲地址
        tr.len    = len;                          // 传输长度
        tr.speed_hz = speed_;    
        tr.bits_per_word = bits_;

        int ret = ioctl(fd_, SPI_IOC_MESSAGE(1), &tr);  // 1 = 一次传输
        return ret >= 0;
    }

    void close() {
        if (fd_ >= 0) { ::close(fd_); fd_ = -1; }
    }

    bool is_open() const { return fd_ >= 0; }

private:
    int fd_ = -1;
    std::string dev_;
    uint8_t  mode_;
    uint8_t  bits_;
    uint32_t speed_;
};