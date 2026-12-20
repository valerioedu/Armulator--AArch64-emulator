#include <mmio.hpp>

using namespace std;

constexpr u8 uartDR = 0x00;
constexpr u8 uartFR = 0x18;

constexpr u32 FR_RXFE = (1U << 4);
constexpr u32 FR_RXFF = (1U << 6);
constexpr u32 FR_TXFE = (1U << 7);

u64 UARTDevice::read(u64 offset, size_t) {
    if (offset == uartDR) {
        lock.acquire();
        if (count == 0) {
            lock.release();
            return 0;
        }

        u64 ret = static_cast<u8>(queue[queueTail]);
        queueTail = (queueTail + 1) % queueSize;
        count--;
        lock.release();
        return ret;
    }

    if (offset == uartFR) {
        u64 flags = FR_TXFE;
        u8 c = count.load(memory_order_acquire);
        if (c == 0) {
            flags |= FR_RXFE;
        }

        if (c == queueSize) {
            flags |= FR_RXFF;
        }

        return flags;
    }

    return 0;
}

void UARTDevice::write(u64 offset, u64 val, size_t) {
    if (offset == uartDR) {
        lock.acquire();
        out.put(static_cast<char>(val));
        out.flush();
        lock.release();
    }
}

void UARTDevice::insert(char c) {
    lock.acquire();
    if (count == queueSize) {
        lock.release();
        return;
    }

    queue[queueHead] = c;
    queueHead = (queueHead + 1) % queueSize;
    count++;
    lock.release();
}