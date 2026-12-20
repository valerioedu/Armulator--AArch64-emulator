#ifndef SOC_HPP
#define SOC_HPP

#include <vector>
#include <core.hpp>
#include <memorybus.hpp>
#include <interrupt.hpp>
#include <atomic>
#include <fstream>

class SoC {
private:
    std::vector<Core> cores;
    std::ifstream& _stream;
    MemoryBus memBus;
    std::shared_ptr<UARTDevice> uart = std::make_shared<UARTDevice>();
    GIC gic;

public:
#if __cplusplus > 202400L
    SoC(std::ifstream& stream, u8 numCores = 1, size_t memSize = 268'435'456) pre(numCores > 0);
#else
    SoC(std::ifstream& stream, u8 numCores = 1, size_t memSize = 268'435'456);
#endif
    void execute();
    void dumpMemory(size_t start, size_t end) const;
    void insert(char c);
};

#endif