#ifndef INTERRUPT_HPP
#define INTERRUPT_HPP

#include <common.hpp>
#include <array>

class GIC {
public:
    struct IRQ {
        u8 priority;
        bool enabled;
        bool pending;
        u32 targetList;     // 1 << coreIdx
    };

    std::array<IRQ, 1020> irqs;
};

#endif