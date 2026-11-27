/*
    This file is part of the Iris PlayStation 2 emulator project.
    Hosted at https://github.com/allkern/iris

    MIT License

    Copyright (c) 2026 Allkern/Lycoder (Lisandro Alarcón)

    Permission is hereby granted, free of charge, to any person obtaining a copy
    of this software and associated documentation files (the "Software"), to deal
    in the Software without restriction, including without limitation the rights
    to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
    copies of the Software, and to permit persons to whom the Software is
    furnished to do so, subject to the following conditions:

    The above copyright notice and this permission notice shall be included in all
    copies or substantial portions of the Software.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
    IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
    FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
    AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
    LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
    OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
    SOFTWARE.
*/

/*  wega/pif3.h - Sony WEGA HVX PIF3 emulation

    Notes: PIF3 is the chip that connects the EG board (EE+GS+IOP) to the
           SF board, it's mapped at IOP 1F814000h. It basically only serves
           as a link to transfer DECI2 packets

           Registers
           ---------
           Offset   Description
           000h     chip id (has to be 81ACh)
           01Ch     FIFO IRQ enable (bit 8 RX, bit 15 TX)
           024h     Host slot (0-connected F00h-disconnected)
           02Ch     FIFO status
           040h-4Ch ? (tx dma stuff?)
           050h-5Ch ? (rx dma stuff?)
           078h     FIFO data
           094h     IRQ stat (1-clear)
           09Ch     IRQ mask
           114h     Control?
           130h     boot mode? (has to be 0)

           Most regs are 16-bit but software uses 8 and 32-bit accesses too.

           FIFO status (02Ch)
           ------------------
           Bit      Description
           8        RX empty
           9        RX low (< 24h bytes)
           10       RX high (> 7E0h bytes)
           11       RX full (800h bytes)
           12       TX empty (always 1)

           Misc:
           PIF3 uses IRQ 9 (normally SPU2 but there's no SPU on the WEGA) as
           a data received IRQ (tx/rx irq enabled, data in rx). IRQ 13 (DEV9)
           is set whenever (status & mask)

           RX (host to IOP) uses DMA channel 4 (normally SPU CORE0)
           TX (IOP to host) uses DMA channel 8 (normally DEV9)
           packets are padded to word boundaries
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

#include "logger.hpp"
#include "iop/intc.hpp"

namespace iris::wega::pif3 {

inline constexpr uint32_t BASE = 0x1f814000;
inline constexpr uint32_t END = 0x1f814fff;
inline constexpr uint32_t SIZE = 0x1000;

inline constexpr uint32_t REG_ID = 0x000;
inline constexpr uint32_t REG_FIFO_IRQ_ENABLE = 0x01c;
inline constexpr uint32_t REG_HOST_SLOT = 0x024;
inline constexpr uint32_t REG_FIFO_STAT = 0x02c;
inline constexpr uint32_t REG_FIFO_DATA = 0x078;
inline constexpr uint32_t REG_IRQ_STAT = 0x094;
inline constexpr uint32_t REG_IRQ_MASK = 0x09c;
inline constexpr uint32_t REG_BOOT_MODE = 0x130;
inline constexpr uint16_t CHIP_ID = 0x81ac;
inline constexpr uint16_t HOST_SLOT_EMPTY = 0x0f00;
inline constexpr uint8_t BOOT_MODE_ROM = 0x08;
inline constexpr uint16_t FIFO_RX_EMPTY = 0x0100;
inline constexpr uint16_t FIFO_RX_LOW = 0x0200;
inline constexpr uint16_t FIFO_RX_HIGH = 0x0400;
inline constexpr uint16_t FIFO_RX_FULL = 0x0800;
inline constexpr uint16_t FIFO_TX_EMPTY = 0x1000;
inline constexpr size_t FIFO_LOW_BYTES = 0x24;
inline constexpr size_t FIFO_HIGH_BYTES = 0x7e0;
inline constexpr size_t FIFO_FULL_BYTES = 0x800;
inline constexpr uint16_t IRQ_RX = 0x0100;
inline constexpr uint16_t IRQ_TX = 0x8000;
inline constexpr size_t PACKET_MIN = 8;
inline constexpr size_t PACKET_MAX = 0x10000;

typedef void (*HostPacketFunc)(void* udata, const uint8_t* data, size_t size);

struct Pif3 {
    uint8_t regs[SIZE];

    std::deque <uint8_t> rx;
    std::vector <uint8_t> tx;

    uint16_t irq_latch;
    bool irq_level;
    bool fifo_irq_level;

    HostPacketFunc host_packet = nullptr;
    void* host_udata = nullptr;

    iop::intc::Intc* intc = nullptr;

    logger::Logger* logger = nullptr;
    size_t logger_id = 0;
};

Pif3* create(logger::Logger* logger, iop::intc::Intc* intc);
void reset(Pif3* pif3);
void attach_host(Pif3* pif3, HostPacketFunc func, void* udata);
void host_send(Pif3* pif3, const uint8_t* data, size_t size);
uint32_t dma_read(Pif3* pif3);
void dma_write(Pif3* pif3, uint32_t data);
uint64_t read8(Pif3* pif3, uint32_t addr);
uint64_t read16(Pif3* pif3, uint32_t addr);
uint64_t read32(Pif3* pif3, uint32_t addr);
void write8(Pif3* pif3, uint32_t addr, uint64_t data);
void write16(Pif3* pif3, uint32_t addr, uint64_t data);
void write32(Pif3* pif3, uint32_t addr, uint64_t data);
void destroy(Pif3* pif3);

}
