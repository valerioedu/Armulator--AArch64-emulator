#ifndef SOC_HPP
#define SOC_HPP

#include <vector>
#include <core.hpp>
#include <memorybus.hpp>
#include <atomic>
#include <fstream>

class SoC {
private:
    std::vector<Core> cores;
    std::ifstream& _stream;
    MemoryBus memBus;

public:
    SoC(std::ifstream& stream, u8 numCores = 1, size_t memSize = 268'435'456);

    void execute();
    void dumpMemory(size_t start, size_t end) const;
};

#endif