#ifndef MEMORYBUS_HPP
#define MEMORYBUS_HPP

#include <common.hpp>
#include <vector>
#include <array>
#include <print>

constexpr u64 memOffset = 0x100000;

class MemoryBus {
private:
    std::vector<std::byte> memory;
    std::array<std::byte, 32768> romMemory;

public:
    MemoryBus(size_t memSize);

    template <typename T>
    T read(u64 addr) const {
        T val{};
        if (addr + sizeof(T) <= memory.size() && addr + sizeof(T) >= addr) [[likely]] {
            memcpy(&val, &memory[addr], sizeof(T));
        } else {
            if (addr >= memOffset && (addr - memOffset + sizeof(T)) <= memory.size()) {
                memcpy(&val, (&memory[addr - memOffset]), sizeof(T));
            } else {
                val = static_cast<T>(-1);
            }
        }

        return val;
    }

    template <typename T>
    void write(u64 addr, T val) {
        if (addr + sizeof(T) <= memory.size() && addr + sizeof(T) >= addr) [[likely]] {
            memcpy(&memory[addr], &val, sizeof(T));
        } else if (addr >= memOffset && (addr - memOffset + sizeof(T)) <= memory.size()) {
            memcpy((&memory[addr - memOffset]), &val, sizeof(T));
        }
    }

    void dumpMemory(size_t start, size_t end) const;
};

#endif