#include <memorybus.hpp>

using namespace std;

MemoryBus::MemoryBus(size_t memSize) {
    memory.resize(memSize, std::byte{0});
    memory[0x2000] = std::byte{42};
}

void MemoryBus::dumpMemory(size_t start, size_t end) const {
    if (end == size_t(-1)) {
        end = memory.size();
    }

    for (size_t i = start; i < end; i++) {
        std::println("{:<#04x}: {:#04x}", i, to_underlying(memory[i]));
    }
}