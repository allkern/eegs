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

#include <cstring>
#include <new>

#include "pif3.hpp"

namespace iris::wega::pif3 {

static uint16_t reg16(Pif3* pif3, uint32_t offset) {
    return pif3->regs[offset] | (pif3->regs[offset + 1] << 8);
}

static void set_reg16(Pif3* pif3, uint32_t offset, uint16_t value) {
    pif3->regs[offset + 0] = value & 0xff;
    pif3->regs[offset + 1] = value >> 8;
}

static uint16_t fifo_status(Pif3* pif3) {
    uint16_t status = FIFO_TX_EMPTY;

    size_t size = pif3->rx.size();

    if (!size) {
        status |= FIFO_RX_EMPTY | FIFO_RX_LOW;
    } else if (size < FIFO_LOW_BYTES) {
        status |= FIFO_RX_LOW;
    } else if (size >= FIFO_FULL_BYTES) {
        status |= FIFO_RX_FULL;
    } else if (size >= FIFO_HIGH_BYTES) {
        status |= FIFO_RX_HIGH;
    }

    return status;
}

static uint16_t irq_status(Pif3* pif3) {
    return pif3->irq_latch;
}

static void update_fifo_irq(Pif3* pif3) {
    uint16_t enable = reg16(pif3, REG_FIFO_IRQ_ENABLE);

    bool level = (enable & IRQ_TX) || ((enable & IRQ_RX) && pif3->rx.size());

    if (level && !pif3->fifo_irq_level && pif3->intc) {
        iop::intc::irq(pif3->intc, iop::intc::SPU2);
    }

    pif3->fifo_irq_level = level;
}

static void update_irq(Pif3* pif3) {
    bool level = (irq_status(pif3) & reg16(pif3, REG_IRQ_MASK)) != 0;

    if (level && !pif3->irq_level && pif3->intc) {
        iop::intc::irq(pif3->intc, iop::intc::DEV9);
    }

    pif3->irq_level = level;
}

static uint32_t pop_word(Pif3* pif3) {
    uint32_t value = 0;

    for (int i = 0; i < 4 && pif3->rx.size(); i++) {
        value |= (uint32_t)pif3->rx.front() << (i * 8);

        pif3->rx.pop_front();
    }

    update_fifo_irq(pif3);

    return value;
}

static void drain_tx(Pif3* pif3) {
    while (pif3->tx.size() >= 2) {
        size_t size = pif3->tx[0] | (pif3->tx[1] << 8);

        if (size < PACKET_MIN) {
            pif3->tx.clear();

            return;
        }

        size_t padded = (size + 3) & ~(size_t)3;

        if (pif3->tx.size() < padded) {
            return;
        }

        std::vector <uint8_t> packet(pif3->tx.begin(), pif3->tx.begin() + size);

        pif3->tx.erase(pif3->tx.begin(), pif3->tx.begin() + padded);

        if (pif3->host_packet) {
            pif3->host_packet(pif3->host_udata, packet.data(), packet.size());
        }
    }
}

static void push_bytes(Pif3* pif3, uint32_t data, int bytes) {
    for (int i = 0; i < bytes; i++) {
        pif3->tx.push_back((data >> (i * 8)) & 0xff);
    }

    drain_tx(pif3);
}

Pif3* create(logger::Logger* logger, iop::intc::Intc* intc) {
    Pif3* pif3 = new Pif3();

    pif3->logger = logger;
    pif3->logger_id = logger::register_source(logger, "pif3");
    pif3->intc = intc;

    reset(pif3);

    return pif3;
}

void reset(Pif3* pif3) {
    std::memset(pif3->regs, 0, sizeof(pif3->regs));

    set_reg16(pif3, REG_ID, CHIP_ID);
    set_reg16(pif3, REG_HOST_SLOT, pif3->host_packet ? 0 : HOST_SLOT_EMPTY);

    pif3->regs[REG_BOOT_MODE] = BOOT_MODE_ROM;

    pif3->rx.clear();
    pif3->tx.clear();
    pif3->irq_latch = 0;
    pif3->irq_level = false;
    pif3->fifo_irq_level = false;
}

void attach_host(Pif3* pif3, HostPacketFunc func, void* udata) {
    pif3->host_packet = func;
    pif3->host_udata = udata;

    set_reg16(pif3, REG_HOST_SLOT, func ? 0 : HOST_SLOT_EMPTY);
}

void host_send(Pif3* pif3, const uint8_t* data, size_t size) {
    pif3->rx.insert(pif3->rx.end(), data, data + size);

    while (pif3->rx.size() & 3) {
        pif3->rx.push_back(0);
    }

    update_fifo_irq(pif3);
}

uint32_t dma_read(Pif3* pif3) {
    return pop_word(pif3);
}

void dma_write(Pif3* pif3, uint32_t data) {
    push_bytes(pif3, data, 4);
}

static uint64_t read(Pif3* pif3, uint32_t addr, int bytes) {
    uint32_t offset = (addr - BASE) & (SIZE - 1);

    if (offset == REG_FIFO_DATA) {
        return pop_word(pif3);
    }

    set_reg16(pif3, REG_FIFO_STAT, fifo_status(pif3));
    set_reg16(pif3, REG_IRQ_STAT, irq_status(pif3));

    uint32_t value = 0;

    for (int i = 0; i < bytes; i++) {
        value |= (uint32_t)pif3->regs[(offset + i) & (SIZE - 1)] << (i * 8);
    }

    // iris_debug(pif3, "Read{} {:03x} -> {:0{}x}", bytes * 8, offset, value, bytes * 2);

    return value;
}

static void write(Pif3* pif3, uint32_t addr, uint64_t data, int bytes) {
    uint32_t offset = (addr - BASE) & (SIZE - 1);

    // iris_debug(pif3, "Write{} {:03x} <- {:0{}x}", bytes * 8, offset, (uint32_t)data, bytes * 2);

    switch (offset) {
        case REG_FIFO_DATA: {
            push_bytes(pif3, (uint32_t)data, bytes);
        } return;

        case REG_FIFO_STAT: return;

        case REG_IRQ_STAT: {
            pif3->irq_latch &= ~(uint16_t)data;

            update_irq(pif3);
        } return;
    }

    for (int i = 0; i < bytes; i++) {
        pif3->regs[(offset + i) & (SIZE - 1)] = (data >> (i * 8)) & 0xff;
    }

    if (offset <= REG_IRQ_MASK + 1 && offset + bytes > REG_IRQ_MASK) {
        update_irq(pif3);
    }

    if (offset <= REG_FIFO_IRQ_ENABLE + 1 && offset + bytes > REG_FIFO_IRQ_ENABLE) {
        update_fifo_irq(pif3);
    }
}

uint64_t read8(Pif3* pif3, uint32_t addr) {
    return read(pif3, addr, 1);
}

uint64_t read16(Pif3* pif3, uint32_t addr) {
    return read(pif3, addr, 2);
}

uint64_t read32(Pif3* pif3, uint32_t addr) {
    return read(pif3, addr, 4);
}

void write8(Pif3* pif3, uint32_t addr, uint64_t data) {
    write(pif3, addr, data, 1);
}

void write16(Pif3* pif3, uint32_t addr, uint64_t data) {
    write(pif3, addr, data, 2);
}

void write32(Pif3* pif3, uint32_t addr, uint64_t data) {
    write(pif3, addr, data, 4);
}

void destroy(Pif3* pif3) {
    delete pif3;
}

}
