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

#include <new>

#include "speed.hpp"

namespace iris::speed {

Speed* create(logger::Logger* logger, iop::intc::Intc* iop_intc, scheduler::Scheduler* sched) {
    Speed* speed = new Speed();

    speed->logger = logger;
    speed->logger_id = logger::register_source(logger, "speed");

    speed->iop_intc = iop_intc;
    speed->sched = sched;
    speed->flash = flash::create(speed->logger);
    speed->ata = ata::create(speed->logger);
    speed->eeprom = eeprom::create(speed->logger);
    speed->dvrp = dvrp::create(speed->logger);
    speed->smap = smap::create(speed->logger);

    flash::init(speed->flash);
    ata::init(speed->ata, speed, sched);
    eeprom::init(speed->eeprom);
    dvrp::init(speed->dvrp, speed);
    smap::init(speed->smap, speed);

    // 0009 - TS
    // 0010 - ES1?
    // 0011 - ES2
    speed->rev1 = 0x0011;
    speed->rev8 |= 2;

    return speed;
}

void reset(Speed* speed) {
    speed->dma_ctrl = 0;
    speed->intr_stat = 0;
    speed->intr_mask = 0;
    speed->pio_dir = 0;
    speed->pio_data = 0;
    speed->xfr_ctrl = 0;
    speed->unknown38 = 0;
    speed->if_ctrl = 0;
    speed->pio_mode = 0;
    speed->mwdma_mode = 0;
    speed->udma_mode = 0;

    ata::reset(speed->ata);
    smap::reset(speed->smap);
}

void destroy(Speed* speed) {
    flash::destroy(speed->flash);
    ata::destroy(speed->ata);
    eeprom::destroy(speed->eeprom);
    dvrp::destroy(speed->dvrp);
    smap::destroy(speed->smap);

    delete speed;
}

uint64_t read8(Speed* speed, uint32_t addr) {
    addr &= 0xffff;

    if (addr >= 0x0100 && addr < 0x4000) {
        return smap::read8(speed->smap, addr);
    }

    if (addr >= 0x4000 && addr < 0x4800) {
        return dvrp::read(speed->dvrp, addr);
    }

    // iris_debug(speed, "read8 {:08x} {:08x}", addr);

    switch (addr) {
        case 0x002e: return eeprom::read(speed->eeprom);
    }

    if (addr & 1) {
        return 0;
    }

    return read16(speed, addr) & 0xff;

    // exit(1);
}
uint64_t read16(Speed* speed, uint32_t addr) {
    addr &= 0xffff;

    if (addr >= 0x4800 && addr < 0x4820) {
        return flash::read16(speed->flash, addr);
    }

    if (addr >= 0x0040 && addr < 0x0060) {
        return ata::read16(speed->ata, addr);
    }

    if (addr >= 0x4000 && addr < 0x4800) {
        return dvrp::read(speed->dvrp, addr);
    }

    if (addr >= 0x0100 && addr < 0x4000) {
        return smap::read16(speed->smap, addr);
    }

    switch (addr) {
        case 0x0000: return speed->rev;
        case 0x0002: return speed->rev1;
        case 0x0004: return speed->rev3;
        case 0x000e: return speed->rev8;
        case 0x0024: return speed->dma_ctrl;
        case 0x0028: return speed->intr_stat;
        case 0x002a: return speed->intr_mask;
        case 0x0032: return speed->xfr_ctrl;
        case 0x0038: return speed->unknown38;
        case 0x0064: return speed->if_ctrl;
    }

    iris_debug(speed, "read16 {:08x} <-------------------------------------------", addr); // exit(1);

    return 0;
}
uint64_t read32(Speed* speed, uint32_t addr) {
    addr &= 0xffff;

    if (addr >= 0x0100 && addr < 0x4000) {
        return smap::read32(speed->smap, addr);
    }

    if (addr >= 0x4800 && addr < 0x4820) {
        return flash::read32(speed->flash, addr);
    }

    if (addr >= 0x4000 && addr < 0x4800) {
        return dvrp::read(speed->dvrp, addr);
    }

    // iris_debug(speed, "read32 {:08x}", addr); // exit(1);

    return 0;
}
void write8(Speed* speed, uint32_t addr, uint64_t data) {
    addr &= 0xffff;

    if (addr >= 0x0100 && addr < 0x4000) {
        smap::write8(speed->smap, addr, data);

        return;
    }

    if (addr >= 0x4000 && addr < 0x4800) {
        dvrp::write(speed->dvrp, addr, data);

        return;
    }

    // iris_debug(speed, "write8 {:08x} {:08x}", addr, data);

    switch (addr) {
        case 0x002c: speed->pio_dir = data; return;
        case 0x002e: eeprom::write(speed->eeprom, data); return;
    }

    if (addr & 1) {
        return;
    }

    write16(speed, addr, data & 0xff);

    // exit(1);
}
void write16(Speed* speed, uint32_t addr, uint64_t data) {
    addr &= 0xffff;

    if (addr >= 0x0100 && addr < 0x4000) {
        smap::write16(speed->smap, addr, data);

        return;
    }

    if (addr >= 0x4800 && addr < 0x4820) {
        flash::write16(speed->flash, addr, data);

        return;
    }

    if (addr >= 0x0040 && addr < 0x0060) {
        ata::write16(speed->ata, addr, data);

        return;
    }

    if (addr >= 0x4000 && addr < 0x4800) {
        dvrp::write(speed->dvrp, addr, data);

        return;
    }

    switch (addr) {
        case 0x0024: speed->dma_ctrl = data; return;
        case 0x0032: speed->xfr_ctrl = data; return;
        case 0x0038: speed->unknown38 = data; /* ??? */ return;
        case 0x0064: speed->if_ctrl = data; return;
        case 0x0070: speed->pio_mode = data; return;
        case 0x0072: speed->mwdma_mode = data; return;
        case 0x0074: speed->udma_mode = data; return;
        case 0x002a: {
            bool pending = speed->intr_stat & speed->intr_mask;

            speed->intr_mask = data;

            if (!pending && (speed->intr_stat & speed->intr_mask)) {
                iop::intc::irq(speed->iop_intc, iop::intc::DEV9);
            }
        } return;
    }

    // iris_debug(speed, "write16 {:08x} {:04x} <-------------------------------------------", addr, (uint16_t)data); // exit(1);

    // iris_debug(speed, "write16 {:08x} {:08x}", addr, data); // exit(1);
}
void write32(Speed* speed, uint32_t addr, uint64_t data) {
    addr &= 0xffff;

    if (addr >= 0x0100 && addr < 0x4000) {
        smap::write32(speed->smap, addr, data);

        return;
    }

    if (addr >= 0x4800 && addr < 0x4820) {
        flash::write32(speed->flash, addr, data);

        return;
    }

    if (addr >= 0x4000 && addr < 0x4800) {
        dvrp::write(speed->dvrp, addr, data);

        return;
    }

    // iris_debug(speed, "write32 {:08x} {:08x}", addr, data); // exit(1);
}

void set_dma_request(Speed* speed, void (*func)(void* udata), void* udata) {
    speed->dma_request = func;
    speed->dma_request_udata = udata;
}

void request_dma(Speed* speed) {
    if (speed->dma_request) {
        speed->dma_request(speed->dma_request_udata);
    }
}

void send_irq(Speed* speed, uint16_t irq) {
    speed->intr_stat |= irq;

    if (speed->intr_stat & speed->intr_mask) {
        iop::intc::irq(speed->iop_intc, iop::intc::DEV9);
    }
}

int load_flash(Speed* speed, const char* path) {
    int ret = flash::load(speed->flash, path);

    if (ret) {
        speed->flash_loaded = 1;
        speed->rev3 |= CAPS_FLASH;
    }

    return ret;
}

int load_hdd(Speed* speed, const char* path) {
    int ret = ata::load(speed->ata, path);

    if (ret) {
        speed->rev3 |= CAPS_ATA;

        ata::set_dvr_mode(speed->ata, speed->rev3 & CAPS_DVR);
    }

    return ret;
}

int load_hdd_id(Speed* speed, const char* path) {
    return ata::load_security_data(speed->ata, path);
}

void set_mac_address(Speed* speed, const uint8_t* mac) {
    uint16_t data[32] = {
        0x0000, 0x0000, 0x0000, 0x0000,
        0x0000, 0x0000, 0x0000, 0x0000,
        0x0000, 0x1000, 0x0000, 0x0000,
        0x0000, 0x0000, 0x0000, 0x0000,
        0x0010, 0x0000, 0x0000, 0x0000,
        0x0000, 0x0000, 0x0000, 0x0000,
        0x1000, 0x0000, 0x0000, 0x0000,
        0x0000, 0x0000, 0x0000, 0x0000
    };

    data[0] = (mac[1] << 8) | mac[0];
    data[1] = (mac[3] << 8) | mac[2];
    data[2] = (mac[5] << 8) | mac[4];
    data[3] = data[0] + data[1] + data[2];

    eeprom::load(speed->eeprom, data);
}

void set_dvrp_enabled(Speed* speed, int enabled) {
    if (enabled) {
        speed->rev3 |= CAPS_DVR;
    } else {
        speed->rev3 &= ~CAPS_DVR;
    }

    ata::set_dvr_mode(speed->ata, enabled);
}

void set_flash_enabled(Speed* speed, int enabled) {
    if (speed->flash_loaded)
        return;

    if (enabled) {
        speed->flash->id = flash::ID_64MBIT;
        speed->rev3 |= CAPS_FLASH;
    } else {
        speed->flash->id = 0;
        speed->rev3 &= ~CAPS_FLASH;
    }
}

void set_smap_enabled(Speed* speed, int enabled) {
    iris_debug(speed, "set smap enabled {}", enabled);

    if (enabled) {
        speed->rev3 |= CAPS_SMAP;
    } else {
        speed->rev3 &= ~CAPS_SMAP;
    }
}

}
