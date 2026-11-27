#include <soc.hpp>

using namespace std;

SoC::SoC(ifstream& stream, u8 numCores, size_t memSize) : memBus{memSize}, _stream(stream) {
    cores.reserve(numCores);
    for (u8 i{0}; i < numCores; i++) {
        cores.emplace_back(memBus);
    }

    cores[0].pc.setValue(memOffset);
    cores[0].write<u32>(memOffset, 0x9101E128);
    cores[0].write<u32>(memOffset + (sizeof(u32)), 0x9100020F);
    cores[0].write<u32>(memOffset + (sizeof(u32) * 2), 0x9100020F);
    cores[0].write<u32>(memOffset + (sizeof(u32) * 3), 0x9100020F);
    cores[0].regs[9].setValue(1234);
    cores[0].regs[16].setValue(64);
    cores[0].regs[15].setValue(0x2000);
    cores[0].regs[12].setValue(42);
}

void SoC::execute() {
    extern atomic_bool quitRequested;
    ExecutionStatus status{ExecutionStatus::Success};
    while (!quitRequested.load(memory_order_relaxed) && status == ExecutionStatus::Success) {
        for (size_t i{0}; i < cores.size(); i++) {
            status = cores[i].execute();
            cores[i].dumpRegisters();
            if (status == ExecutionStatus::Fail) {
                std::println("\nUnsuccessful Execution, exiting...\n");
                break;
            }
        }
    }
}

void SoC::dumpMemory(size_t start, size_t end) const {
    memBus.dumpMemory(start, end);
}