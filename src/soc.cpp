#include <soc.hpp>
#include <chrono>

using namespace std;

#if __cplusplus > 202400L
SoC::SoC(ifstream& stream, u8 numCores, size_t memSize) pre(numCores > 0) : _stream(stream), memBus{memSize} {
#else
SoC::SoC(ifstream& stream, u8 numCores, size_t memSize) : _stream(stream), memBus{memSize}, gic{} {
#endif
    cores.reserve(numCores);
    for (u8 i{0}; i < numCores; i++) {
        cores.emplace_back(memBus, gic);
    }

    size_t bytesLoaded = memBus.loadBinary(_stream, memOffset);
    if (bytesLoaded == 0) {
        println(stderr, "Warning: No binary loaded into memory. Press 'q' to quit.");
    }

    cores[0].pc.setValue(memOffset);
    cores[0].currentSP().setValue(memSize & ~0xFULL);
    memBus.mapMMIO(uartAddr, 0x1000, uart);
}

void SoC::execute() {
    extern atomic_bool quitRequested;
    ExecutionStatus status{ExecutionStatus::Success};

#ifdef BENCHMARK
    int idx = 0;
    auto start = chrono::steady_clock::now();
#endif
    while (!quitRequested.load(memory_order_relaxed) && status == ExecutionStatus::Success) {
        for (size_t i{0}; i < cores.size(); i++) {
            status = cores[i].execute();

#ifdef LOGGING
            cores[i].dumpRegisters();
#endif

            if (status == ExecutionStatus::Fail) {
                std::println("\nUnsuccessful Execution, exiting...\n");
                break;
            }
        }

#ifdef BENCHMARK
        idx++;
#endif
    }

#ifdef BENCHMARK
    auto end = chrono::steady_clock::now();
    auto duration = chrono::duration_cast<chrono::milliseconds>(end - start);
    string freq = "kHz";
    int amount = duration.count();
    if (duration.count() > 1000000) {
        freq = "GHz";
        amount *= 1000000;
    } else if (duration.count() > 1000) {
        freq = "MHz";
        amount *= 1000;
    }

    println("Instructions executed: {}\nTime passed: {}ms\nInstructions rate: {}{}", idx, duration.count(), idx / amount, freq);
#endif
}

void SoC::dumpMemory(size_t start, size_t end) const {
    memBus.dumpMemory(start, end);
}

void SoC::insert(char c) {
    uart->insert(c);
}