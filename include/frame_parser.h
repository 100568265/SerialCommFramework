#pragma once

#include <cstdint>
#include <unistd.h>
#include <vector>
#include <algorithm>
#include <stdio.h>

// 帧格式：[0xAA][len][data...len个][crc8]
//   len  = data 字节数
//   crc8 = 对 [len][data] 计算（和发送端一致）
//   整帧 = len + 3 字节

class FrameParser
{
public:
    static constexpr uint8_t FRAME_HEAD = 0xAA;
    // 把 SerialPort::read 到的原始字节喂进来,追加到内部 buffer
    void feed(const uint8_t *data, size_t n)
    {
        buf_.insert(buf_.end(), data, data + n);
    }

    // 从 buffer 头部尝试切出一个完整帧。
    // 切到 → 把该帧的 data 放进 out,返回 true
    // 切不到(buffer 里还没有完整帧) → 返回 false
    // 上层用法: while (next(frame)) { 处理 frame }
    bool next(std::vector<uint8_t> &out)
    {
        while (true)
        {
            // ── step 1: 找帧头 ──
            if (buf_.empty())
                return false; // 空的，没得切

            if (buf_[0] != FRAME_HEAD)
            {
                // 具体以不是0xAA 找下一个0xAA
                auto it = std::find(buf_.begin(), buf_.end(), FRAME_HEAD);
                if (it == buf_.end())
                {
                    buf_.clear(); // 全是垃圾，清理掉
                    return false;
                }
                buf_.erase(buf_.begin(), it); // 丢掉帧头前面的垃圾(resync)
                // 此刻 buf_[0] == 0xAA，继续往下
            }

            // ── step 2: 够读出 len 吗 ──
            if (buf_.size() < 2)
                return false;

            // ── step 3: 帧收全了吗 ──
            uint8_t len = buf_[1];
            size_t total = static_cast<size_t>(len) + 3; // 头+长度+data+crc
            if (buf_.size() < total)
                return false; // 拆包，没收全，等下次feed

            // ── step 4: 校验 CRC ──
            uint8_t recv_crc = buf_[total - 1];         // 收到的 crc(最后一字节)
            uint8_t calc_crc = crc8(&buf_[1], len + 1); // 对 [len][data] 算,即 buf_[1..1+len]
            if(recv_crc == calc_crc)
            {
                // 好帧:取出整帧
                out.assign(buf_.begin(), buf_.begin() + total);
                buf_.erase(buf_.begin(), buf_.begin() + total); // 从buf_里删掉整帧
                return true;                                    // 交出这一帧
            }
            else
            {
                // 坏帧:这个 0xAA 多半是数据里的假帧头,只退1个字节,重新找
                buf_.erase(buf_.begin(), buf_.begin() + 1);     // 只删一个
                printf("crc校验失败!\n");
                // 不 return,继续 while 循环回 step1 找下一个帧头-0xAA
            }
        }
    }

private:
    // CRC8: 多项式 0x07, init 0x00 —— 用你 scf 框架那版也行,两端一致即可
    static uint8_t crc8(const uint8_t *data, size_t len)
    {
        uint8_t crc = 0x00;
        for (size_t i = 0; i < len; ++i)
        {
            crc ^= data[i];
            for (int b = 0; b < 8; ++b)
                crc = (crc & 0x80) ? (crc << 1) ^ 0x07 : (crc << 1);
        }
        return crc;
    }
    std::vector<uint8_t> buf_;
};