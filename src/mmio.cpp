#include <mmio.hpp>

u64 UARTDevice::read(u64 offset, size_t size) {
    if (offset == uartFR) {
        //TODO
        return 0;
    }

    return 0;
}

void UARTDevice::write(u64 offset, u64 val, size_t size) {
    if (offset == 0x00) {
        out.put(static_cast<char>(val));
        out.flush();
    }
}