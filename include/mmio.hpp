#ifndef MMIO_HPP
#define MMIO_HPP

#include <common.hpp>
#include <array>
#include <iostream>
#include <atomic>

constexpr u64 uartAddr = 0x09000000;

class MMIOSpinlock {
private:
    std::atomic_flag lock = ATOMIC_FLAG_INIT;

public:
    void acquire() {
        while (lock.test_and_set(std::memory_order_acquire)) { }
    }

    void release() {
        lock.clear(std::memory_order_release);
    }
};

class MMIODevice {
public:
    virtual ~MMIODevice() = default;

    virtual u64 read(u64 offset, size_t size) = 0;
    virtual void write(u64 offset, u64 val, size_t size) = 0;
};

class UARTDevice : public MMIODevice {
private:
    std::ostream& out;
    std::array<char, 16> queue;
    MMIOSpinlock lock;
    static constexpr u8 queueSize = 16;
    u8 queueHead = 0;
    u8 queueTail = 0;
    std::atomic<u8> count = 0;

public:
    explicit UARTDevice(std::ostream& stream = std::cout) : out(stream) { }

    u64 read(u64 offset, size_t size) override;
    void write(u64 offset, u64 val, size_t size) override;
    void insert(char c);
};

#endif