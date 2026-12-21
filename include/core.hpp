#ifndef CORE_HPP
#define CORE_HPP

#include <common.hpp>
#include <register.hpp>
#include <memorybus.hpp>
#include <array>
#include <chrono>
#include <thread>
#include <interrupt.hpp>

using GPRegister = Register<u64>;

enum class ExecutionStatus {
    Success,
    Fail
};

class Core {
private:
    static constexpr u64 timerHzFreq = 62'500'000ULL;

    static inline u32 idx = 0;
    u32 coreID;
    u64 cntfrqEl0 = timerHzFreq;
    u64 cntpCtlEl0 = 0;
    u64 cntpCvalEl0 = 0;
    std::chrono::steady_clock::time_point bootTime = std::chrono::steady_clock::now();
    MemoryBus& memoryBus;
    GIC& gic;

    enum class ExceptionLevel {
        EL0,
        EL1,
        EL2,
        EL3
    } exceptionLevel;

    u64 getReg(u8 idx, bool isSp = false);
    void setReg(u8 idx, u64 val, bool isSp = false);

    bool checkCondition(u32 cond) const;

    ExecutionStatus executeBranch(u32 raw);
    ExecutionStatus executeLoadStore(u32 raw);
    ExecutionStatus executeMove(u32 raw);
    ExecutionStatus executeArithmetic(u32 raw);
    ExecutionStatus executeBitfield(u32 raw);
    ExecutionStatus executeSystem(u32 raw);
    ExecutionStatus executeSIMD(u32 raw);
    ExecutionStatus executeCSelection(u32 raw);

    u128 currentPhysicalTicks() const;

    [[nodiscard("Check succesful Handling")]]
    bool handleIRQs();

    [[nodiscard("Check succesful Handling")]]
    bool handleFIQs();

public:
    std::array<GPRegister, 32> regs;
    std::array<VectorRegister, 32> vregs;
    SpecialRegister pc{33, "pc", 0};
    SpecialRegister DAIF{33, "DAIF", 0};
    SpecialRegister NZCV{33,"NZCV", 0};
    SpecialRegister RVBAR_EL3{33, "RVBAR_EL3", 0};
    SpecialRegister SP_EL[4]{{33, "SP_EL0", 0}, {33, "SP_EL1", 0}, {33, "SP_EL2", 0}, {33, "SP_EL3", 0}};
    SpecialRegister ELR_EL[3]{{33, "ELR_EL1", 0}, {33, "ELR_EL2", 0}, {33, "ELR_EL3", 0}};
    SpecialRegister ESR_EL[3]{{33, "ESR_EL1", 0}, {33, "ESR_EL2", 0}, {33, "ESR_EL3", 0}};
    SpecialRegister SPSR_EL[3]{{33, "SPSR_EL1", 0}, {33, "SPSR_EL2", 0}, {33, "SPSR_EL3", 0}};

    u128 instructionsCount = 0;
    bool breakFlag = false;

    Core(MemoryBus& memBus, GIC& g);

    template <typename T>
    T read(u64 addr) const {
        return memoryBus.read<T>(addr);
    }

    template <typename T>
    void write(u64 addr, T val) {
        memoryBus.write<T>(addr, val);
    }

    SpecialRegister& currentSP();
    const SpecialRegister& currentSP() const;

    [[nodiscard("Check successful Execution")]]
    ExecutionStatus execute();

    [[nodiscard("Check successful Execution")]]
    ExecutionStatus coreLoop(std::stop_token stoken);

    void dumpRegisters() const;
    void dumpMemory(size_t start = 0, size_t end = size_t(-1)) const;
};

void setHalt(bool value);
bool getHalt();

#endif