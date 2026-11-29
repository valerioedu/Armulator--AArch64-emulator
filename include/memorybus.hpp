#ifndef MEMORYBUS_HPP
#define MEMORYBUS_HPP

#include <common.hpp>
#include <vector>
#include <array>
#include <print>
#include <fstream>
#include <cstring>
#include <utility>
#include <memory>
#include <mmio.hpp>

constexpr u64 memOffset = 0x40100000;

struct MMIORegion {
    u64 base;
    u64 size;
    std::shared_ptr<MMIODevice> device;
};

class MemoryBus {
private:
    std::vector<std::byte> memory;
    std::array<std::byte, 32768> romMemory;
    std::vector<MMIORegion> mmioRegions;

    const MMIORegion *findMMIO(u64 addr, size_t accessSize) const;

public:
    MemoryBus(size_t memSize);
    void mapMMIO(u64 base, u64 size, std::shared_ptr<MMIODevice> device);

    template <typename T>
    T read(u64 addr) const {
        if (const MMIORegion *region = findMMIO(addr, sizeof(T))) [[unlikely]] {
            u64 raw = region->device->read(addr - region->base, sizeof(T));
            return static_cast<T>(raw);
        }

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
        if (const MMIORegion *region = findMMIO(addr, sizeof(T))) [[unlikely]] {
            u64 raw = 0;
            memcpy(&raw, &val, sizeof(T));
            region->device->write(addr - region->base, raw, sizeof(T));
            return;
        }

        if (addr + sizeof(T) <= memory.size() && addr + sizeof(T) >= addr) [[likely]] {
            memcpy(&memory[addr], &val, sizeof(T));
        } else if (addr >= memOffset && (addr - memOffset + sizeof(T)) <= memory.size()) {
            memcpy((&memory[addr - memOffset]), &val, sizeof(T));
        }
    }

    void dumpMemory(size_t start, size_t end) const;
    size_t loadBinary(std::ifstream& stream, u64 loadAddr = memOffset);
};

#endif