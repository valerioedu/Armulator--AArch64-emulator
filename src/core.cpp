#include <core.hpp>
#include <utility>
#include <iostream>
#include <print>

using namespace std;

static atomic<bool> haltFlag = false;

static u32 computeAddSubNZCV(bool sf, bool op, u64 a, u64 b, u64 res) {
    u32 nzcv = 0;
    if (sf) {
        bool carry = op ? (a >= b) : (res < a);
        bool overflow = op
            ? (((static_cast<i64>(a) ^ static_cast<i64>(b)) &
                (static_cast<i64>(a) ^ static_cast<i64>(res))) < 0)
            : (((static_cast<i64>(a) ^ static_cast<i64>(res)) &
                (static_cast<i64>(b) ^ static_cast<i64>(res))) < 0);

        if ((res >> 63) & 1) {
            nzcv |= (1u << 31);
        }

        if (res == 0) {
            nzcv |= (1u << 30);
        }

        if (carry) {
            nzcv |= (1u << 29);
        }

        if (overflow) {
            nzcv |= (1u << 28);
        }
    } else {
        u32 a32 = static_cast<u32>(a);
        u32 b32 = static_cast<u32>(b);
        u32 r32 = static_cast<u32>(res);
        bool carry = op ? (a32 >= b32) : (r32 < a32);
        bool overflow = op
            ? (((static_cast<i32>(a32) ^ static_cast<i32>(b32)) &
                (static_cast<i32>(a32) ^ static_cast<i32>(r32))) < 0)
            : (((static_cast<i32>(a32) ^ static_cast<i32>(r32)) &
                (static_cast<i32>(b32) ^ static_cast<i32>(r32))) < 0);

        if ((r32 >> 31) & 1) {
            nzcv |= (1u << 31);
        }

        if (r32 == 0) {
            nzcv |= (1u << 30);
        }

        if (carry) {
            nzcv |= (1u << 29);
        }

        if (overflow) {
            nzcv |= (1u << 28);
        }
    }

    return nzcv;
}

void setHalt(bool value) {
    haltFlag = value;
}

bool getHalt() {
    return haltFlag.load(memory_order_relaxed);
}

static std::optional<u64> decodeLogicalImm(bool sf, u32 N, u32 immr, u32 imms) {
    if (!sf && N != 0) {
        return std::nullopt;
    }

    u32 combined = (N << 6) | (~imms & 0x3Fu);
    if (combined == 0) {
        return std::nullopt;
    }

    int len = 31 - std::countl_zero(combined);
    if (len < 1) {
        return std::nullopt;
    }

    u32 esize = 1u << len;
    u32 levels = esize - 1;
    u32 s = imms & levels;
    u32 r = immr & levels;

    if (s == levels) {
        return std::nullopt;
    }

    u64 elem = (1ULL << (s + 1)) - 1;
    if (r != 0) {
        u64 emask = (esize == 64) ? ~0ULL : ((1ULL << esize) - 1);
        elem = ((elem >> r) | (elem << (esize - r))) & emask;
    }

    u64 imm = elem;
    for (u32 step = esize; step < 64; step *= 2) {
        imm |= (imm << step);
    }

    return sf ? imm : (imm & 0xFFFF'FFFFULL);
}

Core::Core(MemoryBus& memBus, GIC& g) : memoryBus(memBus), gic(g) {
    for (u8 i{0}; i < 32; i++) {
        regs[i] = GPRegister{i, 0};
        vregs[i] = VectorRegister{i, 0};
    }

    RVBAR_EL3.setValue(0ULL);
    exceptionLevel = ExceptionLevel::EL3;
    coreID = ++idx;
}

SpecialRegister& Core::currentSP() {
    return SP_EL[to_underlying(exceptionLevel)];
}

const SpecialRegister& Core::currentSP() const {
    return SP_EL[to_underlying(exceptionLevel)];
}

u64 Core::getReg(u8 idx, bool isSp) {
    if (idx == 31) [[unlikely]] {
        return isSp ? currentSP().getValue() : 0ULL;
    }

    if (idx < 31) [[likely]] {
        return regs[idx].getValue();
    } else {
        //TODO: panic function
        exit(1);
        return static_cast<u64>(-1);
    }
}

void Core::setReg(u8 idx, u64 val, bool isSp) {
    if (idx == 31) [[unlikely]] {
        if (isSp) {
            currentSP().setValue(val);
        }

        return;
    }

    if (idx < 31) [[likely]] {
        regs[idx].setValue(val);
    }
}

bool Core::checkCondition(u32 cond) const {
    u64 flags = NZCV.getValue();
    bool n = (flags >> 31) & 1;
    bool z = (flags >> 30) & 1;
    bool c = (flags >> 29) & 1;
    bool v = (flags >> 28) & 1;

    bool result = false;
    switch (cond >> 1) {
        case 0b000: result = z; break;
        case 0b001: result = c; break;
        case 0b010: result = n; break;
        case 0b011: result = v; break;
        case 0b100: result = c && !z; break;
        case 0b101: result = (n == v); break;
        case 0b110: result = (n == v) && !z; break;
        case 0b111: result = true; break;
    }

    if ((cond & 1) && cond != 0b1111) {
        result = !result;
    }

    return result;
}

ExecutionStatus Core::executeBranch(u32 raw) {
    if (extractBits(raw, 30, 26) == 0b00101) {
        u32 op = extractBits(raw, 31, 31);
        u32 imm26 = extractBits(raw, 25, 0);
        i64 offset = signExtend(imm26, 26) * 4;
        u64 target = static_cast<u64>(static_cast<i64>(pc.getValue()) + offset);

        if (op == 1) {
            setReg(30, pc.getValue() + 4, false);
        }

        pc.setValue(target);
        return ExecutionStatus::Success;
    }

    if (extractBits(raw, 31, 24) == 0b01010100 && extractBits(raw, 4, 4) == 0) {
        u32 imm19 = extractBits(raw, 23, 5);
        u32 cond = extractBits(raw, 3, 0);

        if (checkCondition(cond)) {
            i64 offset = signExtend(imm19, 19) * 4;
            u64 target = static_cast<u64>(static_cast<i64>(pc.getValue()) + offset);
            pc.setValue(target);
        } else {
            pc.setValue(pc.getValue() + 4);
        }

        return ExecutionStatus::Success;
    }

    if (extractBits(raw, 30, 25) == 0b011010) {
        bool sf = extractBits(raw, 31, 31) == 1;
        bool op = extractBits(raw, 24, 24) == 1;
        u32 imm19 = extractBits(raw, 23, 5);
        u32 rt = extractBits(raw, 4, 0);

        i64 offset = signExtend(imm19, 19) * 4;
        u64 target = static_cast<u64>(static_cast<i64>(pc.getValue()) + offset);
        u64 rtVal = getReg(rt);
        if (!sf) {
            rtVal &= 0xFFFF'FFFFULL;
        }

        bool branchTaken = op ? (rtVal != 0) : (rtVal == 0);
        pc.setValue(branchTaken ? target : pc.getValue() + 4);
        return ExecutionStatus::Success;
    }

    if (extractBits(raw, 31, 25) == 0b1101011) {
        u32 opc = extractBits(raw, 24, 21);
        u32 op2 = extractBits(raw, 20, 16);
        u32 op3 = extractBits(raw, 15, 10);
        u32 rn = extractBits(raw, 9, 5);
        u32 op4 = extractBits(raw, 4, 0);

        if (op2 != 0b11111) [[unlikely]] {
            return ExecutionStatus::Fail;
        }

        u64 rnVal = getReg(rn);
        if (op3 == 0b000000 && op4 == 0b00000) [[likely]] {
            switch (opc) {
                case 0b0000:
                    pc.setValue(rnVal);
                    return ExecutionStatus::Success;

                case 0b0001:
                    setReg(30, pc.getValue() + 4);
                    pc.setValue(rnVal);
                    return ExecutionStatus::Success;
                
                case 0b0010:
                    pc.setValue(rnVal);
                    return ExecutionStatus::Success;

                case 0b0100: {
                    if (rn != 0b11111 || exceptionLevel == ExceptionLevel::EL0) {
                        return ExecutionStatus::Fail;
                    }

                    size_t elIdx = to_underlying(exceptionLevel) - 1;
                    u64 elr = ELR_EL[elIdx].getValue();
                    u64 spsr = SPSR_EL[elIdx].getValue();
                    u32 targetEl = (spsr >> 2) & 0b11;
                    if (((spsr >> 4) & 1) || targetEl > static_cast<u32>(to_underlying(exceptionLevel))) {
                        return ExecutionStatus::Fail;
                    }

                    NZCV.setValue(spsr & 0xF000'0000ULL);
                    DAIF.setValue(spsr & 0x0000'03C0ULL);
                    exceptionLevel = static_cast<ExceptionLevel>(targetEl);
                    pc.setValue(elr);
                    return ExecutionStatus::Success;
                }

                case 0b0101:
                    return ExecutionStatus::Fail;
            }
        }

        if (op3 == 0b000010 || op3 == 0b000011) {
            return ExecutionStatus::Fail;
        }
    }

    return ExecutionStatus::Fail;
}

ExecutionStatus Core::executeLoadStore(u32 raw) {
    if (extractBits(raw, 29, 24) == 0b111001) {
        u32 size = extractBits(raw, 31, 30);
        u32 opc = extractBits(raw, 23, 22);
        u32 imm12 = extractBits(raw, 21, 10);
        u32 rn = extractBits(raw, 9, 5);
        u32 rt = extractBits(raw, 4, 0);

        u64 offset = static_cast<u64>(imm12) << size;
        u64 addr = getReg(rn, true) + offset;

        if (opc <= 1) {
            if (opc == 1) {
                u64 r{};
                if (size == 3) [[likely]] {
                    r = read<u64>(addr);
                } else if (size == 2) {
                    r = read<u32>(addr);
                } else if (size == 1) {
                    r = read<u16>(addr);
                } else if (size == 0) {
                    r = read<u8>(addr);
                }

                setReg(rt, r, false);
            } else {
                u64 rtVal = getReg(rt, false);
                if (size == 3) [[likely]] {
                    write<u64>(addr, rtVal);
                } else if (size == 2) {
                    write<u32>(addr, static_cast<u32>(rtVal));
                } else if (size == 1) {
                    write<u16>(addr, static_cast<u16>(rtVal));
                } else if (size == 0) {
                    write<u8>(addr, static_cast<u8>(rtVal));
                }
            }
        } else if (opc == 2 || opc == 3) {
            if (size == 3 || (size == 2 && opc == 3)) {
                return ExecutionStatus::Fail;
            }

            u64 r = 0;
            if (size == 0) {
                u8 rawByte = read<u8>(addr);
                i64 sext = signExtend(rawByte, 8);
                r = (opc == 2) ? static_cast<u64>(sext)
                               : (static_cast<u64>(sext) & 0xFFFF'FFFFULL);
            } else if (size == 1) {
                u16 rawHalf = read<u16>(addr);
                i64 sext = signExtend(rawHalf, 16);
                r = (opc == 2) ? static_cast<u64>(sext)
                               : (static_cast<u64>(sext) & 0xFFFF'FFFFULL);
            } else if (size == 2) {
                u32 rawWord = read<u32>(addr);
                r = static_cast<u64>(signExtend(rawWord, 32));
            }

            setReg(rt, r, false);
        } else {
            return ExecutionStatus::Fail;
        }

        pc.setValue(pc.getValue() + 4);
        return ExecutionStatus::Success;
    }

    if (u32 mode = extractBits(raw, 25, 23); extractBits(raw, 29, 27) == 0b101 && mode <= 0b011) {
        u32 opc = extractBits(raw, 31, 30);
        bool v = extractBits(raw, 26, 26) == 1;
        bool l = extractBits(raw, 22, 22) == 1;
        u32 imm7 = extractBits(raw, 21, 15);
        u32 rt2 = extractBits(raw, 14, 10);
        u32 rn = extractBits(raw, 9, 5);
        u32 rt1 = extractBits(raw, 4, 0);

        if ((!v && (opc == 0b11 || (opc == 0b01 && (!l || mode == 0b000)))) || (v && opc == 0b11)) [[unlikely]] {
            return ExecutionStatus::Fail;
        }

        u32 shift = v ? (2 + opc) : (opc == 0b10 ? 3 : 2);
        bool is64Bit = opc == 0b10;

        i64 offset = signExtend(imm7, 7) << shift;
        u64 rnVal = getReg(rn, true);
        u64 wbAddr = rnVal + static_cast<u64>(offset);
        u64 addr = (mode == 0b001) ? rnVal : wbAddr;

        if (v) [[unlikely]] {
            u64 stride = 1ULL << shift;
            if (l) {
                if (opc == 0b00) {
                    vregs[rt1].setValue(memoryBus.read<u32>(addr));
                    vregs[rt2].setValue(memoryBus.read<u32>(addr + stride));
                } else if (opc == 0b01) {
                    vregs[rt1].setValue(memoryBus.read<u64>(addr));
                    vregs[rt2].setValue(memoryBus.read<u64>(addr + stride));
                } else {
                    auto read128 = [&](u64 a) -> u128 {
                        return static_cast<u128>(memoryBus.read<u64>(a)) |
                            (static_cast<u128>(memoryBus.read<u64>(a + 8)) << 64);
                    };

                    vregs[rt1].setValue(read128(addr));
                    vregs[rt2].setValue(read128(addr + stride));
                }
            } else {
                if (opc == 0b00) {
                    memoryBus.write<u32>(addr, static_cast<u32>(vregs[rt1].getValue()));
                    memoryBus.write<u32>(addr + stride, static_cast<u32>(vregs[rt2].getValue()));
                } else if (opc == 0b01) {
                    memoryBus.write<u64>(addr, static_cast<u64>(vregs[rt1].getValue()));
                    memoryBus.write<u64>(addr + stride, static_cast<u64>(vregs[rt2].getValue()));
                } else {
                    auto write128 = [&](u64 a, u128 val) {
                        memoryBus.write<u64>(a, static_cast<u64>(val));
                        memoryBus.write<u64>(a + 8, static_cast<u64>(val >> 64));
                    };

                    write128(addr, vregs[rt1].getValue());
                    write128(addr + stride, vregs[rt2].getValue());
                }
            }
        } else if (l) [[likely]] {
            if (is64Bit) {
                setReg(rt1, memoryBus.read<u64>(addr));
                setReg(rt2, memoryBus.read<u64>(addr + sizeof(u64)));
            } else if (opc == 0b01) {
                setReg(rt1, static_cast<u64>(signExtend(memoryBus.read<u32>(addr), 32)));
                setReg(rt2, static_cast<u64>(signExtend(memoryBus.read<u32>(addr + sizeof(u32)), 32)));
            } else {
                setReg(rt1, memoryBus.read<u32>(addr));
                setReg(rt2, memoryBus.read<u32>(addr + sizeof(u32)));
            }
        } else {
            if (is64Bit) {
                memoryBus.write<u64>(addr, getReg(rt1));
                memoryBus.write<u64>(addr + sizeof(u64), getReg(rt2));
            } else {
                memoryBus.write<u32>(addr, static_cast<u32>(getReg(rt1)));
                memoryBus.write<u32>(addr + sizeof(u32), static_cast<u32>(getReg(rt2)));
            }
        }

        if (mode == 0b001 || mode == 0b011) {
            setReg(rn, wbAddr, true);
        }

        pc.setValue(pc.getValue() + 4);
        return ExecutionStatus::Success;
    }

    if (extractBits(raw, 29, 24) == 0b111000 && extractBits(raw, 21, 21) == 1 && extractBits(raw, 11, 10) == 0b10) {
        u32 size   = extractBits(raw, 31, 30);
        u32 opc    = extractBits(raw, 23, 22);
        u32 rm     = extractBits(raw, 20, 16);
        u32 option = extractBits(raw, 15, 13);
        bool s     = extractBits(raw, 12, 12) == 1;
        u32 rn     = extractBits(raw, 9, 5);
        u32 rt     = extractBits(raw, 4, 0);

        u64 rmVal = getReg(rm, false);
        u64 offset = 0;
        switch (option) {
            case 0b010: 
                offset = rmVal & 0xFFFF'FFFFULL;
                break;

            case 0b011:
                offset = rmVal;
                break;

            case 0b110:
                offset = static_cast<u64>(signExtend(static_cast<u32>(rmVal), 32));
                break;
            
            case 0b111:
                offset = rmVal;
                break;

            default:
                return ExecutionStatus::Fail;
        }

        if (s) {
            offset <<= size;
        }

        u64 addr = getReg(rn, true) + offset;

        if (opc == 0) {
            u64 rtVal = getReg(rt, false);
            if (size == 3) {
                write<u64>(addr, rtVal);
            } else if (size == 2) {
                write<u32>(addr, static_cast<u32>(rtVal));
            } else if (size == 1) {
                write<u16>(addr, static_cast<u16>(rtVal));
            } else {
                write<u8>(addr, static_cast<u8>(rtVal));
            }
        } else if (opc == 1) {
            u64 r = 0;
            if (size == 3) {
                r = read<u64>(addr);
            } else if (size == 2) {
                r = read<u32>(addr);
            } else if (size == 1) {
                r = read<u16>(addr);
            } else {
                r = read<u8>(addr);
            }

            setReg(rt, r, false);
        } else {
            if (size == 3 || (size == 2 && opc == 3)) {
                return ExecutionStatus::Fail;
            }
            u64 r = 0;
            if (size == 0) {
                i64 sext = signExtend(read<u8>(addr), 8);
                r = (opc == 2) ? static_cast<u64>(sext) : (static_cast<u64>(sext) & 0xFFFF'FFFFULL);
            } else if (size == 1) {
                i64 sext = signExtend(read<u16>(addr), 16);
                r = (opc == 2) ? static_cast<u64>(sext) : (static_cast<u64>(sext) & 0xFFFF'FFFFULL);
            } else {
                r = static_cast<u64>(signExtend(read<u32>(addr), 32));
            }

            setReg(rt, r, false);
        }

        pc.setValue(pc.getValue() + 4);
        return ExecutionStatus::Success;
    }

    return ExecutionStatus::Fail;
}

ExecutionStatus Core::executeMove(u32 raw) {
    if (extractBits(raw, 28, 23) == 0b100101) {
        bool sf = extractBits(raw, 31, 31) == 1;
        u32 opc = extractBits(raw, 30, 29);
        u32 hw = extractBits(raw, 22, 21);
        u64 imm16 = extractBits(raw, 20, 5);
        u32 rd = extractBits(raw, 4, 0);

        if (!sf && (hw & 0b10) != 0) {
            return ExecutionStatus::Fail;
        }

        u32 shift = hw * 16;
        u64 shiftedImm = imm16 << shift;
        u64 res = 0;

        if (opc == 0b00) {
            res = ~shiftedImm;
        } else if (opc == 0b10) {
            res = shiftedImm;
        } else if (opc == 0b11) {
            u64 mask = ~(0xFFFFULL << shift);
            res = (getReg(rd, false) & mask) | shiftedImm;
        } else {
            return ExecutionStatus::Fail;
        }

        if (!sf) {
            res &= 0xFFFF'FFFFULL;
        }

        setReg(rd, res, false);
        pc.setValue(pc.getValue() + 4);
        return ExecutionStatus::Success;
    }

    return ExecutionStatus::Fail;
}

ExecutionStatus Core::executeArithmetic(u32 raw) {
    if (extractBits(raw, 28, 23) == 0b100010) {
        bool sf = extractBits(raw, 31, 31) == 1;
        bool op = extractBits(raw, 30, 30) == 1;
        bool s = extractBits(raw, 29, 29) == 1;
        u32 shift = extractBits(raw, 22, 22) * 12;
        u64 imm12 = static_cast<u64>(extractBits(raw, 21, 10)) << shift;
        u32 rn = extractBits(raw, 9, 5);
        u32 rd = extractBits(raw, 4, 0);

        u64 rnVal = getReg(rn, true);
        u64 res = op ? (rnVal - imm12) : (rnVal + imm12);
        if (!sf) [[unlikely]] {
            res &= 0xFFFF'FFFFULL;
        }

        if (s) {
            NZCV.setValue(computeAddSubNZCV(sf, op, rnVal, imm12, res));
            if (rd != 31) {
                setReg(rd, res, false);
            }
        } else {
            setReg(rd, res, true);
        }

        pc.setValue(pc.getValue() + 4);
        return ExecutionStatus::Success;
    }

    if (extractBits(raw, 28, 24) == 0b01011 && extractBits(raw, 21, 21) == 0) {
        u32 shift = extractBits(raw, 23, 22);
        u32 imm6 = extractBits(raw, 15, 10);
        bool sf = (extractBits(raw, 31, 31) == 1);

        if (shift == 0b11 || (!sf && imm6 >= 32)) {
            return ExecutionStatus::Fail;
        }

        bool op = (extractBits(raw, 30, 30) == 1);
        bool s = (extractBits(raw, 29, 29) == 1);
        u32 rm = extractBits(raw, 20, 16);
        u32 rn = extractBits(raw, 9, 5);
        u32 rd = extractBits(raw, 4, 0);

        auto shiftOperand = [&](u64 val) -> u64 {
            if (imm6 == 0) {
                return sf ? val : (val & 0xFFFF'FFFFULL);
            }

            if (sf) {
                switch (shift) {
                    case 0b00: return val << imm6;
                    case 0b01: return val >> imm6;
                    case 0b10: return static_cast<u64>(static_cast<i64>(val) >> imm6);
                    default:   return 0;
                }
            } else {
                u32 v32 = static_cast<u32>(val);
                switch (shift) {
                    case 0b00: return v32 << imm6;
                    case 0b01: return v32 >> imm6;
                    case 0b10: return static_cast<u32>(static_cast<i32>(v32) >> imm6);
                    default:   return 0;
                }
            }
        };

        u64 rnVal = getReg(rn, false);
        u64 rmVal = shiftOperand(getReg(rm, false));
        u64 res = op ? (rnVal - rmVal) : (rnVal + rmVal);
        if (!sf) {
            res &= 0xFFFF'FFFFULL;
        }

        if (s) {
            NZCV.setValue(computeAddSubNZCV(sf, op, rnVal, rmVal, res));
            if (rd != 31) {
                setReg(rd, res, false);
            }
        } else {
            setReg(rd, res, false);
        }

        pc.setValue(pc.getValue() + 4);
        return ExecutionStatus::Success;
	}

    if (extractBits(raw, 28, 24) == 0b10000) {
        bool isPage = extractBits(raw, 31, 31) == 1;
        u32 immlo = extractBits(raw, 30, 29);
        u32 immhi = extractBits(raw, 23, 5);
        u32 rd = extractBits(raw, 4, 0);

        u32 imm21 = (immhi << 2) | immlo;
        i64 offset = signExtend(imm21, 21);

        u64 base = pc.getValue();
        if (isPage) {
            offset <<= 12;
            base &= ~0xFFFULL;
        }

        setReg(rd, static_cast<u64>(static_cast<i64>(base) + offset), false);
        pc.setValue(pc.getValue() + 4);
        return ExecutionStatus::Success;
    }

    if (extractBits(raw, 28, 23) == 0b100100) {
        bool sf = extractBits(raw, 31, 31) == 1;
        u32 opc = extractBits(raw, 30, 29);
        u32 N = extractBits(raw, 22, 22);
        u32 immr = extractBits(raw, 21, 16);
        u32 imms = extractBits(raw, 15, 10);
        u32 rn   = extractBits(raw, 9, 5);
        u32 rd   = extractBits(raw, 4, 0);

        auto immOpt = decodeLogicalImm(sf, N, immr, imms);
        if (!immOpt) [[unlikely]] {
            return ExecutionStatus::Fail;
        }

        u64 imm = *immOpt;
        u64 rnVal = getReg(rn);
        if (!sf) {
            rnVal &= 0xFFFF'FFFFULL;
        }

        u64 ret = 0;
        switch (opc) {
            case 0b00:
                ret = rnVal & imm;
                break;
            
            case 0b01:
                ret = rnVal | imm;
                break;

            case 0b10:
                ret = rnVal ^ imm;
                break;
            
            case 0b11:
                ret = rnVal & imm;
                break;
        }

        if (!sf) {
            ret &= 0xFFFF'FFFFULL;
        }

        if (opc == 0b11) {
            u32 nzcv = 0;
            if (sf ? ((ret >> 63) & 1) : ((ret >> 31) & 1)) {
                nzcv |= (1u << 31);
            }

            if (ret == 0) {
                nzcv |= (1u << 30);
            }

            NZCV.setValue(nzcv);
            setReg(rd, ret);
        } else {
            setReg(rd, ret, true);
        }

        pc.setValue(pc.getValue() + 4);
        return ExecutionStatus::Success;
    }

    return ExecutionStatus::Fail;
}

ExecutionStatus Core::executeBitfield(u32 raw) {
    (void)raw;
    return ExecutionStatus::Fail;
}

ExecutionStatus Core::executeSystem(u32 raw) {
    if (raw == 0b11010101000000110010000000011111) {
        pc.setValue(pc.getValue() + 4);
        return ExecutionStatus::Success;
    }

    if (extractBits(raw, 31, 22) == 0b1101010100) {
        bool isRead = extractBits(raw, 21, 21) == 1;
        u32 sysReg = extractBits(raw, 20, 5);
        u32 rt = extractBits(raw, 4, 0);

        if (isRead) {
            u128 val = 0;
            switch (sysReg) {
                case 0xDF00:
                    val = static_cast<u128>(cntfrqEl0);
                    break;

                case 0xDF01:
                    val = currentPhysicalTicks();
                    break;

                case 0xDF21:
                    if ((cntpCtlEl0 & 1) && currentPhysicalTicks() >= cntpCvalEl0) {
                        cntpCtlEl0 |= (1ULL << 2);
                    } else {
                        cntpCtlEl0 &= ~(1ULL << 2);
                    }

                    val = static_cast<u128>(cntpCtlEl0);
                    break;

                case 0xDF20:
                    val = static_cast<u128>(static_cast<i128>(cntpCvalEl0 - currentPhysicalTicks()));
                    break;

                case 0xDF22:
                    val = static_cast<u128>(cntpCvalEl0);
                    break;

                default:
                    return ExecutionStatus::Fail;
            }

            setReg(rt, val, false);
        } else {
            u64 val = getReg(rt, false);
            switch (sysReg) {
                case 0xDF00:
                    cntfrqEl0 = val;
                    break;

                case 0xDF21:
                    cntpCtlEl0 = (val & 0b11);
                    break;
                
                case 0xDF20:
                    cntpCvalEl0 = currentPhysicalTicks() + static_cast<i32>(val & 0xFFFF'FFFFULL);
                    break;

                case 0xDF22:
                    cntpCvalEl0 = val;
                    break;

                default:
                    return ExecutionStatus::Fail;
            }
        }

        pc.setValue(pc.getValue() + 4);
        return ExecutionStatus::Success;
    }

    return ExecutionStatus::Fail;
}

ExecutionStatus Core::executeSIMD(u32 raw) {
    (void)raw;
    return ExecutionStatus::Fail;
}

ExecutionStatus Core::executeCSelection(u32 raw) {
    (void)raw;
    return ExecutionStatus::Fail;
}

ExecutionStatus Core::execute() {
    u32 raw = read<u32>(pc.getValue());
    u32 op0 = extractBits(raw, 28, 25);
    switch (op0) {
        case 0b1000:
        case 0b1001: {
            u32 opImm = extractBits(raw, 25, 23);
            if (opImm == 0b101) {
                return executeMove(raw);
            }

            if (opImm == 0b110 || opImm == 0b111) {
                return executeBitfield(raw);
            }

            return executeArithmetic(raw);
        }

        case 0b1010:
        case 0b1011: {
            if (extractBits(raw, 31, 24) == 0b11010100 ||
                extractBits(raw, 31, 22) == 0b1101010100) {
                return executeSystem(raw);
            }

            return executeBranch(raw);
        }

        case 0b0100:
        case 0b0110:
        case 0b1100:
        case 0b1110:
            return executeLoadStore(raw);

        case 0b0101:
        case 0b1101: {
            if (extractBits(raw, 29, 21) == 0b011010100) {
                return executeCSelection(raw);
            }

            return executeArithmetic(raw);
        }

        case 0b0111:
        case 0b1111:
            return executeSIMD(raw);
    }

    return ExecutionStatus::Fail;
}

bool Core::handleIRQs() {
    for (auto& irq : gic.irqs) {
        if (irq.pending && irq.targetList & (1u << (coreID - 1))) {
            return true;
        }
    }

    return false;
}

bool Core::handleFIQs() {
    return false;
}

void Core::dumpRegisters() const {
    cout << hex << showbase << endl;
    println("[Core {:#d}]\n", coreID);
    for (int i = 0; i < 30; i += 2) {
        println("{:<4}: {:#x}\t{:<4}: {:#x}",
             regs[i].getName(), regs[i].getValue(),
             regs[i + 1].getName(), regs[i + 1].getValue());
    }

    println("{:<4}: {:#x}\t{:<4}: {:#x}",
             regs[30].getName(), regs[30].getValue(),
             currentSP().getName(), currentSP().getValue());

    println("\nPC: {:#x}", pc.getValue());

    cout << dec << noshowbase;
}

void Core::dumpMemory(size_t start, size_t end) const {
    memoryBus.dumpMemory(start, end);
}

u128 Core::currentPhysicalTicks() const {
    auto now = chrono::steady_clock::now();
    auto elapsedNs = chrono::duration_cast<std::chrono::nanoseconds>(now - bootTime).count();
    return (static_cast<u128>(elapsedNs) * timerHzFreq / 1'000'000'000ULL);
}

ExecutionStatus Core::coreLoop(stop_token stoken) {
    ExecutionStatus ret;

    do {
        if (breakFlag || haltFlag.load(memory_order_relaxed)) [[unlikely]] {
            while (!stoken.stop_requested() && (breakFlag || haltFlag.load(memory_order_relaxed))) {
                this_thread::yield();
            }

            if (stoken.stop_requested()) {
                break;
            }
        }

        ret = execute();
        if (ret == ExecutionStatus::Fail) [[unlikely]] {
            break;
        }

#ifdef LOGGING
        dumpRegisters();
#endif

        instructionsCount++;

        if ((instructionsCount & 0x3FF) == 0) [[unlikely]] {
            if (stoken.stop_requested()) {
                break;
            }

            u64 daif = DAIF.getValue();
            if (!(daif & (1u << 7))) {
                if (!handleIRQs()) {

                }
            }

            if (!(daif & (1u << 6))) {
                if (!handleFIQs()) {

                }
            }
        }
    } while (true);

    return ret;
}