#include <soc.hpp>
#include <chrono>

using namespace std;

#if __cplusplus > 202400L
SoC::SoC(ifstream& stream, u8 numCores, size_t memSize) pre(numCores > 0) : _stream(stream), memBus{memSize}, gic{} {
#else
SoC::SoC(ifstream& stream, u8 numCores, size_t memSize) : _stream(stream), memBus{memSize}, gic{} {
#endif
    cores.reserve(numCores);
    for (u8 i{0}; i < numCores; i++) {
        cores.emplace_back(memBus, gic);
    }

    size_t bytesLoaded = memBus.loadBinary(_stream, memOffset);
    if (bytesLoaded == 0) {
        println(stderr, "Warning: No binary loaded into memory. Press 'Ctrl+Q' to quit.");
    } else {
        println("Press 'Ctrl+Q' to quit. Press 'Ctrl+H' to halt.\n");
    }

    for (auto& core : cores) {
        core.pc.setValue(memOffset);
        core.currentSP().setValue((memOffset + memSize) & ~0xFULL);
    }

    memBus.mapMMIO(uartAddr, 0x1000, uart);
}

void SoC::execute() {
    extern atomic_bool quitRequested;
    stop_source stopSource;
    atomic<bool> fail{false};
    vector<jthread> threads;
    threads.reserve(cores.size());

#ifdef BENCHMARK
    auto start = chrono::steady_clock::now();
#endif

    for (Core& core : cores) {
        threads.emplace_back([&core, stoken = stopSource.get_token(), &stopSource, &fail]() {
            if (core.coreLoop(stoken) == ExecutionStatus::Fail) {
                fail.store(true, memory_order_relaxed);
                stopSource.request_stop();
            }
        });
    }

    while (!stopSource.stop_requested()) {
        if (quitRequested.load(memory_order_relaxed)) {
            stopSource.request_stop();
            break;
        }

        this_thread::sleep_for(chrono::milliseconds(10));
    }

    threads.clear();

#ifdef BENCHMARK
    auto end = chrono::steady_clock::now();
    double secs = chrono::duration<double>(end - start).count();

    u128 totalInsts = 0;
    for (const auto& core : cores) {
        totalInsts += core.instructionsCount;
    }

    double rate = (secs > 0.0) ? (static_cast<double>(totalInsts) / secs) : 0.0;
    string_view unit = "Hz";
    if (rate >= 1e9) {
        rate /= 1e9; unit = "GHz";
    } else if (rate >= 1e6) {
        rate /= 1e6; unit = "MHz";
    } else if (rate >= 1e3) {
        rate /= 1e3; unit = "kHz";
    }

    println("Instructions executed: {}\nTime passed: {:.3f}ms\nInstructions rate: {:.2f} {}",
            totalInsts, secs * 1000.0, rate, unit);
#endif
}

void SoC::dumpMemory(size_t start, size_t end) const {
    memBus.dumpMemory(start, end);
}

void SoC::insert(char c) {
    uart->insert(c);
}