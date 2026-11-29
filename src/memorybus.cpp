#include <memorybus.hpp>

using namespace std;

MemoryBus::MemoryBus(size_t memSize) {
    memory.resize(memSize, byte{0});
}

void MemoryBus::dumpMemory(size_t start, size_t end) const {
    if (end == size_t(-1)) {
        end = memory.size();
    }

    for (size_t i = start; i < end; i++) {
        println("{:<#04x}: {:#04x}", i, to_underlying(memory[i]));
    }
}

size_t MemoryBus::loadBinary(ifstream& stream, u64 loadAddr) {
    if (!stream) {
        return 0;
    }

    stream.seekg(0, ios::end);
    streamsize size = stream.tellg();
    stream.seekg(0, ios::beg);

    if (size <= 0) {
        return 0;
    }

    size_t offset = 0;
    if (loadAddr >= memOffset) {
        offset = static_cast<size_t>(loadAddr - memOffset);
    } else if (loadAddr < memory.size()) {
        offset = static_cast<size_t>(loadAddr);
    } else {
        throw runtime_error("Invalid load address");
    }

    if (offset + static_cast<size_t>(size) > memory.size()) {
        throw runtime_error("Binary exceeds allocated MemoryBus size");
    }

    stream.read(reinterpret_cast<char*>(&memory[offset]), size);
    return static_cast<size_t>(stream.gcount());
}

void MemoryBus::mapMMIO(u64 base, u64 size, shared_ptr<MMIODevice> device) {
    mmioRegions.push_back({base, size, device});
}

const MMIORegion *MemoryBus::findMMIO(u64 addr, size_t accessSize) const {
    for (const auto& region : mmioRegions) {
        if (addr >= region.base && (addr - region.base + accessSize) <= region.size) {
            return &region;
        }
    }

    return nullptr;
}