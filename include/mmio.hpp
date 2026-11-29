#ifndef MMIO_HPP
#define MMIO_HPP

#include <common.hpp>
#include <cstddef>
#include <iostream>

constexpr u64 uartAddr = 0x09000000;
constexpr u8 uartFR = 0x18;

class MMIODevice {
public:
    virtual ~MMIODevice() = default;

    virtual u64 read(u64 offset, size_t size) = 0;
    virtual void write(u64 offset, u64 val, size_t size) = 0;
};

class UARTDevice : public MMIODevice {
private:
    std::ostream& out;

public:
    explicit UARTDevice(std::ostream& stream = std::cout) : out(stream) { }

    u64 read(u64 offset, size_t size) override;
    void write(u64 offset, u64 val, size_t size) override;
};

#endif