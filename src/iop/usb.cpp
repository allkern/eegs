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

#include "usb.hpp"
#include "bus.hpp"
#include "usb/kbd.hpp"
#include "usb/mouse.hpp"
#include "usb/msd.hpp"
#include "usb/an986.hpp"

#include "kp2/p2io.hpp"

namespace iris::usb {

// HcInterruptStatus/HcInterruptEnable/HcInterruptDisable
#define OHCI_INTR_SO   0x00000001 // Scheduling overrun
#define OHCI_INTR_WDH  0x00000002 // Writeback done head
#define OHCI_INTR_SF   0x00000004 // Start of frame
#define OHCI_INTR_RD   0x00000008 // Resume detected
#define OHCI_INTR_UE   0x00000010 // Unrecoverable error
#define OHCI_INTR_FNO  0x00000020 // Frame number overflow
#define OHCI_INTR_RHSC 0x00000040 // Root hub status change
#define OHCI_INTR_OC   0x40000000 // Ownership change
#define OHCI_INTR_MIE  0x80000000 // Master interrupt enable

// HcControl
#define OHCI_CTL_CBSR  0x00000003 // Control/bulk service ratio
#define OHCI_CTL_PLE   0x00000004 // Periodic list enable
#define OHCI_CTL_IE    0x00000008 // Isochronous enable
#define OHCI_CTL_CLE   0x00000010 // Control list enable
#define OHCI_CTL_BLE   0x00000020 // Bulk list enable
#define OHCI_CTL_HCFS  0x000000c0 // Host controller functional state
#define OHCI_CTL_IR    0x00000100 // Interrupt routing
#define OHCI_CTL_RWC   0x00000200 // Remote wakeup connected
#define OHCI_CTL_RWE   0x00000400 // Remote wakeup enable

#define OHCI_USB_RESET       0x00
#define OHCI_USB_RESUME      0x40
#define OHCI_USB_OPERATIONAL 0x80
#define OHCI_USB_SUSPEND     0xc0

// HcCommandStatus
#define OHCI_STATUS_HCR 0x00000001 // Host controller reset
#define OHCI_STATUS_CLF 0x00000002 // Control list filled
#define OHCI_STATUS_BLF 0x00000004 // Bulk list filled
#define OHCI_STATUS_OCR 0x00000008 // Ownership change request

// HcRhPortStatus
#define OHCI_PORT_CCS  0x00000001 // Current connect status
#define OHCI_PORT_PES  0x00000002 // Port enable status
#define OHCI_PORT_PSS  0x00000004 // Port suspend status
#define OHCI_PORT_POCI 0x00000008 // Port over-current indicator
#define OHCI_PORT_PRS  0x00000010 // Port reset status
#define OHCI_PORT_PPS  0x00000100 // Port power status
#define OHCI_PORT_LSDA 0x00000200 // Low speed device attached
#define OHCI_PORT_CSC  0x00010000 // Connect status change
#define OHCI_PORT_PESC 0x00020000 // Port enable status change
#define OHCI_PORT_PSSC 0x00040000 // Port suspend status change
#define OHCI_PORT_OCIC 0x00080000 // Over-current indicator change
#define OHCI_PORT_PRSC 0x00100000 // Port reset status change

// Endpoint descriptor fields (16 bytes: control, tailP, headP, nextED)
#define OHCI_ED_K 0x00004000 // Skip
#define OHCI_ED_F 0x00008000 // Format (1 = isochronous)
#define OHCI_ED_H 0x00000001 // Halted (headP bit 0)
#define OHCI_ED_C 0x00000002 // Toggle carry (headP bit 1)

// Transfer descriptor control field (general TD)
#define OHCI_TD_DP_SHIFT 19
#define OHCI_TD_DP_MASK  0x3
#define OHCI_TD_CC_SHIFT 28

// OHCI completion (condition) codes
#define OHCI_CC_NOERROR        0x0
#define OHCI_CC_STALL          0x4
#define OHCI_CC_DEVICENOTRESP  0x5

// A USB frame is 1 ms. The scheduler is clocked at the EE clock
#define OHCI_FRAME_CYCLES 294912

// HCCA layout offsets
#define HCCA_FRAMENUMBER 0x80
#define HCCA_DONEHEAD    0x84

static inline uint32_t ohci_read_dword(Usb* usb, uint32_t addr) {
    return iop::bus::read32(usb->hw.bus, addr);
}

static inline void ohci_write_dword(Usb* usb, uint32_t addr, uint32_t data) {
    iop::bus::write32(usb->hw.bus, addr, data);
}

static void ohci_read_buf(Usb* usb, uint32_t addr, uint8_t* buf, int len) {
    for (int i = 0; i < len; i++)
        buf[i] = iop::bus::read8(usb->hw.bus, addr + i);
}

static void ohci_write_buf(Usb* usb, uint32_t addr, const uint8_t* buf, int len) {
    for (int i = 0; i < len; i++)
        iop::bus::write8(usb->hw.bus, addr + i, buf[i]);
}

static void ohci_update_irq(Usb* usb) {
    if ((usb->hc_interrupt_enable & OHCI_INTR_MIE) &&
        (usb->hc_interrupt_status & usb->hc_interrupt_enable & 0x7fffffff)) {
        iop::intc::irq(usb->hw.intc, iop::intc::USB);
    }
}

static void ohci_set_interrupt(Usb* usb, uint32_t bit) {
    usb->hc_interrupt_status |= bit;
    ohci_update_irq(usb);
}

// Note: Assert RHSC if any root hub port has an unacknowledged change pending. This is
//       needed because a device may already be connected before the driver enables
//       interrupts/goes operational, and a software reset clears HcInterruptStatus.
static void ohci_update_rhsc(Usb* usb) {
    uint32_t change_mask = OHCI_PORT_CSC | OHCI_PORT_PESC | OHCI_PORT_PSSC |
                           OHCI_PORT_OCIC | OHCI_PORT_PRSC;

    for (int i = 0; i < OHCI_NUM_PORTS; i++) {
        if (usb->hc_rh_port_status[i] & change_mask) {
            ohci_set_interrupt(usb, OHCI_INTR_RHSC);

            return;
        }
    }
}

static device::Device* ohci_find_device(Usb* usb, int addr) {
    for (int i = 0; i < OHCI_NUM_PORTS; i++) {
        device::Device* dev = &usb->device[i];

        if (dev->connected && dev->address == addr)
            return dev;
    }

    return NULL;
}

static int ohci_service_td(Usb* usb, uint32_t ed_addr, uint32_t* ed) {
    uint32_t head = ed[2] & 0xfffffff0;
    uint32_t tail = ed[1] & 0xfffffff0;

    if (head == tail)
        return 0;

    uint32_t td_addr = head;
    uint32_t td[4];

    for (int i = 0; i < 4; i++)
        td[i] = ohci_read_dword(usb, td_addr + i * 4);

    int fa = ed[0] & 0x7f;
    int en = (ed[0] >> 7) & 0xf;
    int dir = (ed[0] >> 11) & 3;

    int dp = (td[0] >> OHCI_TD_DP_SHIFT) & OHCI_TD_DP_MASK;
    int pid;

    if (dir == 1) {
        pid = device::USB_PID_OUT;
    } else if (dir == 2) {
        pid = device::USB_PID_IN;
    } else {
        pid = dp;
    }

    uint32_t cbp = td[1];
    uint32_t be  = td[3];
    uint32_t next_td = td[2] & 0xfffffff0;

    int buf_len = 0;
    if (cbp != 0)
        buf_len = (int)(be - cbp) + 1;
    if (buf_len < 0)
        buf_len = 0;

    uint8_t temp[8192];

    if (buf_len > (int)sizeof(temp))
        buf_len = sizeof(temp);

    device::Device* dev = ohci_find_device(usb, fa);

    int result;

    if (!dev) {
        // iris_debug(usb, "TD {:08x}: no device at address {} (ep={} pid={})", td_addr, fa, en, pid);
        result = device::USB_ACK_NODEV;
    } else if (pid == device::USB_PID_IN) {
        result = device::transfer(dev, pid, en, temp, buf_len);
    } else {
        if (buf_len)
            ohci_read_buf(usb, cbp, temp, buf_len);

        result = device::transfer(dev, pid, en, temp, buf_len);
    }

    if (result == device::USB_ACK_NAK)
        return 0;

    int cc = OHCI_CC_NOERROR;
    int actual = 0;

    if (result == device::USB_ACK_NODEV) {
        cc = OHCI_CC_DEVICENOTRESP;
    } else if (result == device::USB_ACK_STALL) {
        cc = OHCI_CC_STALL;
    } else {
        actual = result;

        if (pid == device::USB_PID_IN && actual > 0) {
            ohci_write_buf(usb, cbp, temp, actual);
        }
    }

    if (cc == OHCI_CC_NOERROR) {
        if (actual >= buf_len) {
            td[1] = 0;
        } else {
            td[1] = cbp + actual;
        }
    }

    td[0] = (td[0] & 0x0fffffff) | ((uint32_t)cc << OHCI_TD_CC_SHIFT);
    td[2] = usb->done_queue;

    usb->done_queue = td_addr;
    usb->hc_done_head = td_addr;

    for (int i = 0; i < 4; i++)
        ohci_write_dword(usb, td_addr + i * 4, td[i]);

    if (cc == OHCI_CC_NOERROR) {
        ed[2] = next_td | (ed[2] & OHCI_ED_C);
    } else {
        ed[2] |= OHCI_ED_H;
    }

    ohci_write_dword(usb, ed_addr + 8, ed[2]);

    return 1;
}

static void ohci_service_ed_list(Usb* usb, uint32_t ed_addr) {
    int guard = 0;

    while (ed_addr && guard++ < 64) {
        uint32_t ed[4];

        for (int i = 0; i < 4; i++)
            ed[i] = ohci_read_dword(usb, ed_addr + i * 4);

        uint32_t next_ed = ed[3] & 0xfffffff0;

        if (!(ed[0] & OHCI_ED_K) && !(ed[2] & OHCI_ED_H) && !(ed[0] & OHCI_ED_F)) {
            int td_guard = 0;

            while (td_guard++ < 16) {
                if ((ed[2] & 0xfffffff0) == (ed[1] & 0xfffffff0))
                    break;
                if (ed[2] & OHCI_ED_H)
                    break;
                if (!ohci_service_td(usb, ed_addr, ed))
                    break;
            }
        }

        ed_addr = next_ed;
    }
}

static void ohci_schedule_frame(Usb* usb);

static void ohci_frame(void* udata, int overshoot) {
    Usb* usb = (Usb*)udata;

    (void)overshoot;

    ohci_schedule_frame(usb);

    if ((usb->hc_control & OHCI_CTL_HCFS) != OHCI_USB_OPERATIONAL)
        return;

    // PSBBN relies on this bit, otherwise the hci will
    // overwrite executable code during linux boot
    // (i.e. after the PlayStation 2 logo appears)
    bool bus_master = usb->hw.bus->dma->dpcr2 & 0x08000000;

    if (!bus_master)
        return;

    usb->hc_fm_number = (usb->hc_fm_number + 1) & 0xffff;
    usb->hc_fm_remaining = usb->hc_fm_interval & 0x3fff;

    if (usb->hc_hcca)
        ohci_write_dword(usb, usb->hc_hcca + HCCA_FRAMENUMBER, usb->hc_fm_number & 0xffff);

    ohci_set_interrupt(usb, OHCI_INTR_SF);

    // Periodic (interrupt) list for this frame
    if (usb->hc_control & OHCI_CTL_PLE) {
        uint32_t intr_ed = 0;

        if (usb->hc_hcca)
            intr_ed = ohci_read_dword(usb, usb->hc_hcca + ((usb->hc_fm_number & 0x1f) * 4));

        if (intr_ed) {
            ohci_service_ed_list(usb, intr_ed);
        }
    }

    // Control list
    if (usb->hc_control & OHCI_CTL_CLE) {
        ohci_service_ed_list(usb, usb->hc_control_head_ed);
        usb->hc_command_status &= ~OHCI_STATUS_CLF;
    }

    // Bulk list
    if (usb->hc_control & OHCI_CTL_BLE) {
        ohci_service_ed_list(usb, usb->hc_bulk_head_ed);
        usb->hc_command_status &= ~OHCI_STATUS_BLF;
    }

    // Write back the done queue once the driver has acknowledged the previous one
    if (usb->done_queue && !(usb->hc_interrupt_status & OHCI_INTR_WDH)) {
        uint32_t done = usb->done_queue;

        // Low bit signals other unmasked interrupts are pending
        if (usb->hc_interrupt_status & usb->hc_interrupt_enable & 0x7fffffff & ~OHCI_INTR_WDH)
            done |= 1;

        if (usb->hc_hcca)
            ohci_write_dword(usb, usb->hc_hcca + HCCA_DONEHEAD, done);

        usb->hc_done_head = 0;
        usb->done_queue = 0;

        // iris_debug(usb, "writeback done head {:08x}, raising WDH (intr_enable={:08x})", //     done & ~0xf, usb->hc_interrupt_enable);

        ohci_set_interrupt(usb, OHCI_INTR_WDH);
    }
}

static void ohci_schedule_frame(Usb* usb) {
    scheduler::Event event;

    event.callback = ohci_frame;
    event.cycles = OHCI_FRAME_CYCLES;
    event.name = "USB OHCI frame";
    event.udata = usb;

    scheduler::schedule(usb->hw.sched, event);
}

static void ohci_soft_reset(Usb* usb) {
    usb->hc_control = OHCI_USB_SUSPEND;
    usb->hc_command_status = 0;
    usb->hc_interrupt_status = 0;
    usb->hc_interrupt_enable = 0;
    usb->hc_hcca = 0;
    usb->hc_period_current_ed = 0;
    usb->hc_control_head_ed = 0;
    usb->hc_control_current_ed = 0;
    usb->hc_bulk_head_ed = 0;
    usb->hc_bulk_current_ed = 0;
    usb->hc_done_head = 0;
    usb->hc_fm_remaining = 0;
    usb->done_queue = 0;
}

static void ohci_roothub_reset(Usb* usb) {
    for (int i = 0; i < OHCI_NUM_PORTS; i++) {
        device::Device* dev = &usb->device[i];

        if (!dev->connected) {
            usb->hc_rh_port_status[i] = OHCI_PORT_PPS;

            continue;
        }

        device::reset(dev);

        usb->hc_rh_port_status[i] = OHCI_PORT_CCS | OHCI_PORT_PPS | OHCI_PORT_CSC;
    }

    ohci_update_rhsc(usb);
}

static void ohci_port_write(Usb* usb, int port, uint32_t data) {
    uint32_t* ps = &usb->hc_rh_port_status[port];

    // iris_debug(usb, "write RhPortStatus[{}] = {:08x} (status was {:08x})", port, data, *ps);

    if (data & OHCI_PORT_CCS)  // ClearPortEnable
        *ps &= ~OHCI_PORT_PES;

    if ((data & OHCI_PORT_PES) && (*ps & OHCI_PORT_CCS)) // SetPortEnable
        *ps |= OHCI_PORT_PES;

    if ((data & OHCI_PORT_PSS) && (*ps & OHCI_PORT_CCS)) // SetPortSuspend
        *ps |= OHCI_PORT_PSS;

    if (data & OHCI_PORT_POCI) // ClearSuspendStatus
        *ps &= ~OHCI_PORT_PSS;

    if ((data & OHCI_PORT_PRS) && (*ps & OHCI_PORT_CCS)) {
        // SetPortReset: a port reset returns the device to the default address
        device::reset(&usb->device[port]);

        *ps &= ~OHCI_PORT_PRS;
        *ps |= OHCI_PORT_PES | OHCI_PORT_PRSC;

        ohci_set_interrupt(usb, OHCI_INTR_RHSC);

        // iris_debug(usb, "port {} reset", port);
    }

    if (data & OHCI_PORT_PPS)  // SetPortPower
        *ps |= OHCI_PORT_PPS;

    if (data & OHCI_PORT_LSDA) // ClearPortPower
        *ps &= ~OHCI_PORT_PPS;

    *ps &= ~(data & (OHCI_PORT_CSC | OHCI_PORT_PESC | OHCI_PORT_PSSC | OHCI_PORT_OCIC | OHCI_PORT_PRSC));
}

static void p2io_apply_config(Usb* usb, device::Device* dev) {
    kp2::p2io::P2io* p2io = kp2::p2io::from_device(dev);

    if (!p2io)
        return;

    kp2::p2io::set_input_type(p2io, usb->p2io_input_type);

    for (int i = 0; i < USB_P2IO_DONGLE_COUNT; i++) {
        if (usb->p2io_dongle_path[i][0]) {
            kp2::p2io::load_dongle(p2io, i, usb->p2io_dongle_path[i]);
        }
    }
}

static const struct {
    const char* name;
    void (*create)(device::Device* dev);
} usb_device_types[USB_DEVICE_TYPE_COUNT] = {
    { "None", nullptr },          // USB_DEVICE_NONE
    { "Keyboard", kbd::create },  // USB_DEVICE_KEYBOARD
    { "Mouse", mouse::create },   // USB_DEVICE_MOUSE
    { "Thumb drive", msd::create },
    { "AN986 Pegasus Ethernet", an986::create },
    { "Konami Python 2 I/O board", kp2::p2io::create },
};

const char* device_type_name(int type) {
    if (type < 0 || type >= USB_DEVICE_TYPE_COUNT)
        return NULL;

    return usb_device_types[type].name;
}

int get_port_device(Usb* usb, int port) {
    if (port < 0 || port >= OHCI_NUM_PORTS)
        return USB_DEVICE_NONE;

    return usb->device_type[port];
}

void set_port_device(Usb* usb, int port, int type) {
    if (port < 0 || port >= OHCI_NUM_PORTS)
        return;

    if (type < 0 || type >= USB_DEVICE_TYPE_COUNT)
        return;

    device::Device* dev = &usb->device[port];

    device::free(dev);

    dev->logger = usb->logger;
    dev->logger_id = usb->logger_id;

    usb->device_type[port] = type;

    if (usb_device_types[type].create) {
        usb_device_types[type].create(dev);

        if (type == USB_DEVICE_MSD && usb->msd_path[port][0])
            msd::set_image(dev, usb->msd_path[port]);

        if (type == USB_DEVICE_P2IO)
            p2io_apply_config(usb, dev);

        usb->hc_rh_port_status[port] = OHCI_PORT_CCS | OHCI_PORT_PPS | OHCI_PORT_CSC;
    } else {
        usb->hc_rh_port_status[port] = OHCI_PORT_PPS | OHCI_PORT_CSC;
    }

    ohci_set_interrupt(usb, OHCI_INTR_RHSC);

    // iris_debug(usb, "port {} device set to {} (status={:08x})", port, usb_device_types[type].name, usb->hc_rh_port_status[port]);
}

void msd_set_image(Usb* usb, int port, const char* path) {
    if (port < 0 || port >= OHCI_NUM_PORTS)
        return;

    if (path) {
        strncpy(usb->msd_path[port], path, USB_MSD_PATH_MAX - 1);
        usb->msd_path[port][USB_MSD_PATH_MAX - 1] = '\0';
    } else {
        usb->msd_path[port][0] = '\0';
    }

    if (usb->device_type[port] == USB_DEVICE_MSD)
        msd::set_image(&usb->device[port], usb->msd_path[port]);
}

static void p2io_reapply(Usb* usb) {
    for (int i = 0; i < OHCI_NUM_PORTS; i++) {
        if (usb->device_type[i] == USB_DEVICE_P2IO) {
            p2io_apply_config(usb, &usb->device[i]);
        }
    }
}

void p2io_set_input_type(Usb* usb, int type) {
    usb->p2io_input_type = type;

    p2io_reapply(usb);
}

void p2io_set_dongle(Usb* usb, int which, const char* path) {
    if (which < 0 || which >= USB_P2IO_DONGLE_COUNT)
        return;

    if (path) {
        strncpy(usb->p2io_dongle_path[which], path, USB_P2IO_PATH_MAX - 1);

        usb->p2io_dongle_path[which][USB_P2IO_PATH_MAX - 1] = '\0';
    } else {
        usb->p2io_dongle_path[which][0] = '\0';
    }

    p2io_reapply(usb);
}

Usb* create(logger::Logger* logger, iop::intc::Intc* intc, iop::bus::Bus* bus, scheduler::Scheduler* sched) {
    Usb* usb = new Usb();

    usb->logger = logger;
    usb->logger_id = logger::register_source(logger, "usb");

    usb->hw.intc = intc;
    usb->hw.bus = bus;
    usb->hw.sched = sched;

    reset(usb);

    return usb;
}

void reset(Usb* usb) {
    auto hw = usb->hw;

    logger::Logger* logger = usb->logger;
    size_t logger_id = usb->logger_id;

    int configured = usb->configured;
    int device_type[OHCI_NUM_PORTS];
    char msd_path[OHCI_NUM_PORTS][USB_MSD_PATH_MAX];

    int p2io_input_type = usb->p2io_input_type;
    char p2io_dongle_path[USB_P2IO_DONGLE_COUNT][USB_P2IO_PATH_MAX];

    memcpy(p2io_dongle_path, usb->p2io_dongle_path, sizeof(p2io_dongle_path));

    for (int i = 0; i < OHCI_NUM_PORTS; i++)
        device_type[i] = usb->device_type[i];

    memcpy(msd_path, usb->msd_path, sizeof(msd_path));

    new (usb) Usb();

    usb->hw = hw;

    usb->logger = logger;
    usb->logger_id = logger_id;

    usb->hc_control = OHCI_USB_RESET;
    usb->hc_fm_interval = 0x2edf;
    usb->hc_ls_threshold = 0x628;

    usb->hc_rh_descriptor_a = (1u << 24) | (1u << 9) | OHCI_NUM_PORTS;
    usb->hc_rh_descriptor_b = 0;
    usb->hc_rh_status = 0;

    if (!configured) {
        device_type[0] = USB_DEVICE_KEYBOARD;

        for (int i = 1; i < OHCI_NUM_PORTS; i++) {
            device_type[i] = USB_DEVICE_NONE;
        }
    }

    usb->configured = 1;

    memcpy(usb->msd_path, msd_path, sizeof(usb->msd_path));

    usb->p2io_input_type = p2io_input_type;

    memcpy(usb->p2io_dongle_path, p2io_dongle_path, sizeof(usb->p2io_dongle_path));

    for (int i = 0; i < OHCI_NUM_PORTS; i++)
        set_port_device(usb, i, device_type[i]);

    ohci_schedule_frame(usb);
}

void destroy(Usb* usb) {
    for (int i = 0; i < OHCI_NUM_PORTS; i++)
        device::free(&usb->device[i]);

    delete usb;
}

uint64_t read32(Usb* usb, uint32_t addr) {
    addr &= 0xff;

    switch (addr) {
        case USB_HC_REVISION:         return 0x10;
        case USB_HC_CONTROL:          return usb->hc_control;
        case USB_HC_COMMANDSTATUS:    return usb->hc_command_status;
        case USB_HC_INTERRUPTSTATUS:  return usb->hc_interrupt_status;
        case USB_HC_INTERRUPTENABLE:  return usb->hc_interrupt_enable;
        case USB_HC_INTERRUPTDISABLE: return usb->hc_interrupt_enable;
        case USB_HC_HCCA:             return usb->hc_hcca;
        case USB_HC_PERIODCURRENTED:  return usb->hc_period_current_ed;
        case USB_HC_CONTROLHEADED:    return usb->hc_control_head_ed;
        case USB_HC_CONTROLCURRENTED: return usb->hc_control_current_ed;
        case USB_HC_BULKHEADED:       return usb->hc_bulk_head_ed;
        case USB_HC_BULKCURRENTED:    return usb->hc_bulk_current_ed;
        case USB_HC_DONEHEAD:         return usb->hc_done_head;
        case USB_HC_FMINTERVAL:       return usb->hc_fm_interval;
        case USB_HC_FMREMAINING:      return usb->hc_fm_remaining;
        case USB_HC_FMNUMBER:         return usb->hc_fm_number;
        case USB_HC_PERIODICSTART:    return usb->hc_periodic_start;
        case USB_HC_LSTHRESHOLD:      return usb->hc_ls_threshold;
        case USB_HC_RHDESCRIPTORA:    return usb->hc_rh_descriptor_a;
        case USB_HC_RHDESCRIPTORB:    return usb->hc_rh_descriptor_b;
        case USB_HC_RHSTATUS:         return usb->hc_rh_status;
    }

    if (addr >= USB_HC_RHPORTSTATUS && addr < USB_HC_RHPORTSTATUS + OHCI_NUM_PORTS * 4) {
        int port = (addr - USB_HC_RHPORTSTATUS) >> 2;

        // iris_debug(usb, "read RhPortStatus[{}] = {:08x}", port, usb->hc_rh_port_status[port]);

        return usb->hc_rh_port_status[port];
    }

    // iris_debug(usb, "unhandled read at {:02x}", addr);

    return 0;
}

void write32(Usb* usb, uint32_t addr, uint64_t data) {
    addr &= 0xff;

    uint32_t v = (uint32_t)data;

    switch (addr) {
        case USB_HC_REVISION: return;
        case USB_HC_CONTROL: {
            uint32_t old_state = usb->hc_control & OHCI_CTL_HCFS;
            usb->hc_control = v;
            uint32_t new_state = v & OHCI_CTL_HCFS;

            if (new_state != old_state) {
                // const char* names[] = { "RESET", "RESUME", "OPERATIONAL", "SUSPEND" };
                // iris_debug(usb, "HcControl={:08x} state->{} (PLE={} CLE={} BLE={} IE={})", //     v, names[new_state >> 6],
                //     !!(v & OHCI_CTL_PLE), !!(v & OHCI_CTL_CLE),
                //     !!(v & OHCI_CTL_BLE), !!(v & OHCI_CTL_IE));

                if (new_state == OHCI_USB_RESET) {
                    ohci_roothub_reset(usb);
                }

                if (new_state == OHCI_USB_OPERATIONAL)
                    ohci_update_rhsc(usb);
            }
            return;
        }
        case USB_HC_COMMANDSTATUS: {
            if (v & OHCI_STATUS_HCR)
                ohci_soft_reset(usb);

            usb->hc_command_status |= v & (OHCI_STATUS_CLF | OHCI_STATUS_BLF | OHCI_STATUS_OCR);

            if (v & OHCI_STATUS_OCR)
                ohci_set_interrupt(usb, OHCI_INTR_OC);
        } return;
        case USB_HC_INTERRUPTSTATUS: {
            usb->hc_interrupt_status &= ~v; // write 1 to clear
            ohci_update_irq(usb);
        } return;
        case USB_HC_INTERRUPTENABLE: {
            usb->hc_interrupt_enable |= v;
            ohci_update_irq(usb);
        } return;
        case USB_HC_INTERRUPTDISABLE: {
            usb->hc_interrupt_enable &= ~v;
            ohci_update_irq(usb);
        } return;
        case USB_HC_HCCA: {
            usb->hc_hcca = v & 0xffffff00;
        } return;
        case USB_HC_PERIODCURRENTED: {
            usb->hc_period_current_ed = v & 0xfffffff0;
        } return;
        case USB_HC_CONTROLHEADED: {
            usb->hc_control_head_ed = v & 0xfffffff0;
        } return;
        case USB_HC_CONTROLCURRENTED: {
            usb->hc_control_current_ed = v & 0xfffffff0;
        } return;
        case USB_HC_BULKHEADED: {
            usb->hc_bulk_head_ed = v & 0xfffffff0;
        } return;
            
        case USB_HC_BULKCURRENTED: {
            usb->hc_bulk_current_ed = v & 0xfffffff0;
        } return;
            
        case USB_HC_DONEHEAD: {
            usb->hc_done_head = v;
        } return;
            
        case USB_HC_FMINTERVAL: {
            usb->hc_fm_interval = v;
        } return;
        case USB_HC_FMREMAINING: return;
        case USB_HC_FMNUMBER: return;
        case USB_HC_PERIODICSTART: {
            usb->hc_periodic_start = v;
        } return;
        case USB_HC_LSTHRESHOLD: {
            usb->hc_ls_threshold = v;
        } return;
        case USB_HC_RHDESCRIPTORA: {
            usb->hc_rh_descriptor_a = (v & 0xffffff00) | OHCI_NUM_PORTS;
            // Keep the number of downstream ports fixed
        } return;
        case USB_HC_RHDESCRIPTORB: {
            usb->hc_rh_descriptor_b = v;
        } return;
        case USB_HC_RHSTATUS: {
            if (v & 0x00010000) { // SetGlobalPower
                for (int i = 0; i < OHCI_NUM_PORTS; i++)
                    usb->hc_rh_port_status[i] |= OHCI_PORT_PPS;
            }
            if (v & 0x00000001) { // ClearGlobalPower
                for (int i = 0; i < OHCI_NUM_PORTS; i++)
                    usb->hc_rh_port_status[i] &= ~OHCI_PORT_PPS;
            }
            if (v & 0x00008000) // SetRemoteWakeupEnable
                usb->hc_rh_status |= 0x00008000;
            if (v & 0x80000000) // ClearRemoteWakeupEnable
                usb->hc_rh_status &= ~0x00008000;
        } return;
    }

    if (addr >= USB_HC_RHPORTSTATUS && addr < USB_HC_RHPORTSTATUS + OHCI_NUM_PORTS * 4) {
        int port = (addr - USB_HC_RHPORTSTATUS) >> 2;

        ohci_port_write(usb, port, v);

        return;
    }

    // iris_debug(usb, "unhandled write {:08x} at {:02x}", v, addr);
}

void kbd_key(Usb* usb, uint8_t usage, int pressed) {
    for (int i = 0; i < OHCI_NUM_PORTS; i++) {
        if (usb->device_type[i] == USB_DEVICE_KEYBOARD) {
            kbd::key(&usb->device[i], usage, pressed);
        }
    }
}

void mouse_move(Usb* usb, int dx, int dy, int dz) {
    for (int i = 0; i < OHCI_NUM_PORTS; i++) {
        if (usb->device_type[i] == USB_DEVICE_MOUSE) {
            mouse::move(&usb->device[i], dx, dy, dz);
        }
    }
}

void mouse_button(Usb* usb, int button, int pressed) {
    for (int i = 0; i < OHCI_NUM_PORTS; i++) {
        if (usb->device_type[i] == USB_DEVICE_MOUSE) {
            mouse::button(&usb->device[i], button, pressed);
        }
    }
}

}
