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

#include <algorithm>
#include <cstring>
#include <ctime>
#include <string_view>

#include "deci2host.hpp"

namespace iris::wega::deci2host {

inline constexpr uint32_t ELF_MAGIC = 0x464c457f;
inline constexpr uint32_t SEGMENT_LOAD = 1;

struct Header {
    uint16_t length;
    uint16_t protocol;
    uint8_t source;
    uint8_t destination;
};

static uint16_t rd16(const uint8_t* p) {
    return p[0] | (p[1] << 8);
}

static uint32_t rd32(const uint8_t* p) {
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void wr16(std::vector <uint8_t>& buf, size_t offset, uint16_t value) {
    buf[offset + 0] = value & 0xff;
    buf[offset + 1] = value >> 8;
}

static void wr32(std::vector <uint8_t>& buf, size_t offset, uint32_t value) {
    for (int i = 0; i < 4; i++) {
        buf[offset + i] = (value >> (i * 8)) & 0xff;
    }
}

static std::vector <uint8_t> make_packet(uint16_t protocol, uint8_t source, uint8_t destination, size_t payload) {
    std::vector <uint8_t> packet(HEADER_SIZE + payload, 0);

    wr16(packet, 0, (uint16_t)packet.size());
    wr16(packet, 4, protocol);

    packet[6] = source;
    packet[7] = destination;

    return packet;
}

static std::vector <uint8_t> make_dbgp(uint8_t type, size_t payload) {
    std::vector <uint8_t> packet = make_packet(PROTO_EE_DBGP, NODE_HOST, NODE_EE, DBGP_HEADER_SIZE + payload);

    packet[HEADER_SIZE + 2] = type;

    return packet;
}

static void send_iop_connect(Deci2Host* host) {
    std::vector <uint8_t> packet = make_packet(PROTO_DCMP, NODE_HOST, NODE_IOP, DCMP_HEADER_SIZE + 0x14);

    packet[8] = DCMP_TYPE_CONNECT;
    packet[9] = DCMP_CODE_CONNECT;

    wr32(packet, 0x10, (uint32_t)EE_BOOT_RUN_EELOAD);
    wr32(packet, 0x14, (uint32_t)(EE_BOOT_RUN_EELOAD >> 32));

    pif3::host_send(host->pif3, packet.data(), packet.size());
}

static void send_node_connect(Deci2Host* host, uint8_t node) {
    std::vector <uint8_t> packet = make_packet(PROTO_DCMP, NODE_HOST, node, DCMP_HEADER_SIZE);

    packet[8] = DCMP_TYPE_CONNECT;
    packet[9] = DCMP_CODE_CONNECT;

    pif3::host_send(host->pif3, packet.data(), packet.size());
}

static void find_elf_symbols(Deci2Host* host, const std::vector <uint8_t>& elf) {
    host->ee_opt = 0;
    host->ee_call_param = 0;

    uint32_t shoff = rd32(&elf[0x20]);
    uint16_t shentsize = rd16(&elf[0x2e]);
    uint16_t shnum = rd16(&elf[0x30]);

    if (shentsize < 0x28 || (size_t)shoff + (size_t)shnum * shentsize > elf.size()) {
        return;
    }

    for (uint16_t i = 0; i < shnum; i++) {
        const uint8_t* sh = &elf[shoff + (size_t)i * shentsize];

        if (rd32(sh + 0x04) != SECTION_SYMTAB) {
            continue;
        }

        uint32_t link = rd32(sh + 0x18);

        if (link >= shnum) {
            return;
        }

        const uint8_t* strsh = &elf[shoff + (size_t)link * shentsize];

        uint32_t symoff = rd32(sh + 0x10);
        uint32_t symsize = rd32(sh + 0x14);
        uint32_t stroff = rd32(strsh + 0x10);
        uint32_t strsize = rd32(strsh + 0x14);

        if ((size_t)symoff + symsize > elf.size() || (size_t)stroff + strsize > elf.size()) {
            return;
        }

        for (uint32_t sym = 0; sym + 0x10 <= symsize; sym += 0x10) {
            uint32_t name = rd32(&elf[symoff + sym]);
            uint32_t value = rd32(&elf[symoff + sym + 4]);

            if (name >= strsize) {
                continue;
            }

            const char* str = (const char*)&elf[stroff + name];
            const void* end = memchr(str, 0, strsize - name);

            if (!end) {
                continue;
            }

            size_t len = (const char*)end - str;

            std::string_view view(str, len);

            if (view == "g_opt") {
                host->ee_opt = value;
            } else if (view == "g_alarmParam") {
                host->ee_call_param = value;
            }
        }

        return;
    }
}

static bool prepare_main_elf(Deci2Host* host) {
    host->chunks.clear();
    host->next_chunk = 0;

    if (!host->fs) {
        iris_warning(host, "No SF board files loaded");

        return false;
    }

    memfs::NodePtr node = memfs::lookup(host->fs, MAIN_ELF_PATH);

    if (!node || node->directory) {
        iris_error(host, "\"{}\" is missing from the SF board files", MAIN_ELF_PATH);

        return false;
    }

    const std::vector <uint8_t>& elf = node->data;

    if (elf.size() < 0x34 || rd32(elf.data()) != ELF_MAGIC || elf[4] != 1 || elf[5] != 1) {
        iris_error(host, "\"{}\" isn't a 32-bit little-endian ELF", MAIN_ELF_PATH);

        return false;
    }

    host->entry = rd32(&elf[0x18]);

    find_elf_symbols(host, elf);

    uint32_t phoff = rd32(&elf[0x1c]);
    uint16_t phentsize = rd16(&elf[0x2a]);
    uint16_t phnum = rd16(&elf[0x2c]);

    for (uint16_t i = 0; i < phnum; i++) {
        size_t ph = (size_t)phoff + (size_t)i * phentsize;

        if (ph + 0x20 > elf.size()) {
            iris_error(host, "\"{}\" has a truncated program header table", MAIN_ELF_PATH);

            return false;
        }

        uint32_t type = rd32(&elf[ph + 0x00]);
        uint32_t offset = rd32(&elf[ph + 0x04]);
        uint32_t vaddr = rd32(&elf[ph + 0x08]);
        uint32_t filesz = rd32(&elf[ph + 0x10]);

        if (type != SEGMENT_LOAD || !filesz) {
            continue;
        }

        if ((size_t)offset + filesz > elf.size()) {
            iris_error(host, "\"{}\" has a segment past the end of the file", MAIN_ELF_PATH);

            return false;
        }

        for (uint32_t done = 0; done < filesz; done += WRMEM_CHUNK) {
            uint32_t size = std::min<uint32_t>(WRMEM_CHUNK, filesz - done);

            Chunk chunk;

            chunk.address = vaddr + done;
            chunk.data.assign(elf.begin() + offset + done, elf.begin() + offset + done + size);

            while (chunk.data.size() & 3) {
                chunk.data.push_back(0);
            }

            host->chunks.push_back(std::move(chunk));
        }
    }

    return host->chunks.size() != 0;
}

static void send_next_chunk(Deci2Host* host) {
    const Chunk& chunk = host->chunks[host->next_chunk++];

    std::vector <uint8_t> packet = make_dbgp(DBGP_TYPE_WRMEM, DBGP_MEM_HEADER_SIZE + chunk.data.size());

    size_t data = HEADER_SIZE + DBGP_HEADER_SIZE;

    packet[data + 1] = DBGP_ALIGN_WORD;

    wr32(packet, data + 4, chunk.address);
    wr32(packet, data + 8, (uint32_t)chunk.data.size());

    std::copy(chunk.data.begin(), chunk.data.end(), packet.begin() + data + DBGP_MEM_HEADER_SIZE);

    pif3::host_send(host->pif3, packet.data(), packet.size());
}

static void send_run(Deci2Host* host) {
    std::vector <uint8_t> packet = make_dbgp(DBGP_TYPE_RUN, DBGP_RUN_SIZE);

    wr32(packet, HEADER_SIZE + DBGP_HEADER_SIZE, host->entry);

    pif3::host_send(host->pif3, packet.data(), packet.size());

    host->boot_state = BOOT_RUNNING;
}

static void start_boot(Deci2Host* host) {
    if (!prepare_main_elf(host)) {
        host->boot_state = BOOT_DONE;

        return;
    }

    // iris_info(host, "Loading \"{}\" into the EE ({} packets, entry {:08x})", MAIN_ELF_PATH, host->chunks.size(), host->entry);

    host->boot_state = BOOT_LOADING;

    send_next_chunk(host);
}

static void handle_ee_dbgp(Deci2Host* host, const Header& header, const uint8_t* data, size_t size) {
    if (size < HEADER_SIZE + DBGP_HEADER_SIZE) {
        iris_warning(host, "Short EE DBGP packet ({} bytes)", size);

        return;
    }

    const uint8_t* dbgp = data + HEADER_SIZE;

    uint8_t type = dbgp[2];
    uint8_t result = dbgp[4];

    switch (type) {
        case DBGP_TYPE_BREAKR: {
            iris_info(host, "EE stopped (reason {:02x})", result);

            if (host->boot_state == BOOT_IDLE) {
                start_boot(host);
            }
        } return;

        case DBGP_TYPE_WRMEMR: {
            if (host->boot_state != BOOT_LOADING) {
                return;
            }

            if (result) {
                host->boot_state = BOOT_DONE;

                return;
            }

            if (host->next_chunk < host->chunks.size()) {
                // if (host->next_chunk % 100 == 0) {
                //     iris_debug(host, "Loaded {}/{} packets", host->next_chunk, host->chunks.size());
                // }

                send_next_chunk(host);
            } else {
                host->chunks.clear();

                send_run(host);
            }
        } return;

        case DBGP_TYPE_RUNR: {
            host->boot_state = BOOT_DONE;

            // if (result) {
            //     iris_error(host, "EE refused to run \"{}\" (result {:02x})", MAIN_ELF_PATH, result);
            // } else {
            //     iris_info(host, "EE is running \"{}\"", MAIN_ELF_PATH);
            // }
        } return;
    }

    // iris_debug(host, "EE DBGP type={:02x} code={:02x} result={:02x}", type, dbgp[3], result);
}

static void handle_ee_ktty(Deci2Host* host, const uint8_t* data, size_t size) {
    for (size_t i = HEADER_SIZE + 4; i < size; i++) {
        char c = (char)data[i];

        if (c == '\n') {
            if (host->ee_tty.size()) {
                iris_info(host, "EE: {}", host->ee_tty);
            }

            host->ee_tty.clear();
        } else if (c && c != '\r') {
            host->ee_tty += c;
        }
    }
}

struct DtMessage {
    uint8_t magic;
    uint8_t type;
    uint8_t group;
    uint8_t command;
    uint8_t id;
    uint32_t size;
    const uint8_t* payload;
    size_t available;
};

static void send_dt(Deci2Host* host, uint8_t magic, uint8_t type, uint8_t group, uint8_t command, uint8_t id, const std::vector <uint8_t>& payload) {
    size_t first = std::min(payload.size(), MAX_PACKET_SIZE - HEADER_SIZE - DTT_HEADER_SIZE);

    std::vector <uint8_t> packet = make_packet(PROTO_DT, NODE_HOST, NODE_EE, DTT_HEADER_SIZE + first);

    uint8_t* dtt = packet.data() + HEADER_SIZE;
    uint32_t size = (uint32_t)payload.size();

    dtt[0] = magic;
    dtt[2] = (type << 4) | DTT_TYPE_EVENT;
    dtt[3] = group;
    dtt[5] = command;
    dtt[6] = id;
    dtt[8] = size >> 24;
    dtt[9] = size >> 16;
    dtt[10] = size >> 8;
    dtt[11] = size;

    std::copy(payload.begin(), payload.begin() + first, packet.begin() + HEADER_SIZE + DTT_HEADER_SIZE);

    pif3::host_send(host->pif3, packet.data(), packet.size());

    for (size_t done = first; done < payload.size();) {
        size_t chunk = std::min(payload.size() - done, MAX_PACKET_SIZE - HEADER_SIZE);

        packet = make_packet(PROTO_DT, NODE_HOST, NODE_EE, chunk);

        std::copy(payload.begin() + done, payload.begin() + done + chunk, packet.begin() + HEADER_SIZE);

        pif3::host_send(host->pif3, packet.data(), packet.size());

        done += chunk;
    }
}

static void reply_dt(Deci2Host* host, const DtMessage& msg, const std::vector <uint8_t>& payload) {
    send_dt(host, DTT_MAGIC_REPLY, msg.type, msg.group, msg.command, msg.id, payload);
}

static void send_dt_event(Deci2Host* host, uint8_t event, const std::vector <uint8_t>& payload) {
    send_dt(host, DTT_MAGIC_REQUEST, DTT_TYPE_EVENT, 0, event, 0, payload);
}

struct DtCall {
    uint8_t type;
    uint8_t group;
    uint8_t command;
    uint16_t reply_size;
    const char* name;
};

static const DtCall dt_calls[] = {
    { 0, 0x00, 0x0a, 0x012, "SystemConfig" },
    { 0, 0x03, 0x02, 0x006, "InputChange" },
    { 0, 0x09, 0x01, 0x020, "RegistryInit" },
    { 0, 0x09, 0x02, 0x202, "RegistryRead" },
    { 0, 0x0d, 0x01, 0x019, "GetTime" },
    { 0, 0x14, 0x00, 0x001, "Attach" },
    { 0, 0x14, 0x01, 0x001, "Detach" },
    { 0, 0x14, 0x03, 0x001, "NotifyEegsAppStartup" },
    { 0, 0x14, 0x04, 0x001, "NotifyEegsAppKilled" },
    { 0, 0x14, 0x05, 0x001, "RequestLaunchEmmaApplication" },
    { 0, 0x14, 0x08, 0x016, "GetIrdStatus" },
    { 0, 0x14, 0x09, 0x001, "LoadBgm" },
    { 0, 0x14, 0x0a, 0x001, "UnloadBgm" },
    { 0, 0x15, 0x00, 0x040, "TuningListUpdate" },
    { 0, 0x18, 0x00, 0x404, "SettingGetAll" },
    { 0, 0x18, 0x01, 0x004, "SettingGetMode" },
    { 0, 0x18, 0x02, 0x001, "SettingGet2" },
    { 0, 0x18, 0x03, 0x001, "SettingGetInputMode" },
    { 0, 0x18, 0x04, 0x078, "SettingGetBlock" },
    { 0, 0x18, 0x09, 0x001, "Setting9" },
    { 0, 0x18, 0x0a, 0x001, "Setting10" },
    { 0, 0x18, 0x0c, 0x001, "SettingSiStandbyCache" },
    { 0, 0x18, 0x0e, 0x001, "SettingGGuideStandbyCache" },
    { 0, 0x19, 0x00, 0x010, "DigitalChannelChange" },
    { 0, 0x1c, 0x00, 0x001, "GetCardStatus" },
    { 1, 0x07, 0x10, 0x001, "SetPAndGStatus" },
    { 1, 0x07, 0x12, 0x002, "ChangeLastBroadcastMedia" },
    { 1, 0x08, 0x05, 0x008, "Tuner5" },
    { 1, 0x09, 0x09, 0x002, "ChannelChange9" },
    { 1, 0x09, 0x11, 0x003, "ChannelChange17" },
    { 1, 0x09, 0x12, 0x001, "ChannelChange18" },
    { 1, 0x09, 0x13, 0x001, "ChangeLastBroadcastMedia" },
    { 1, 0x0c, 0x11, 0x004, "GetMsStatus" },
    { 1, 0x0f, 0x00, 0x07f, "GetSettingInfo" },
};

static uint8_t bcd(int value) {
    return ((value / 10) << 4) | (value % 10);
}

static std::vector <uint8_t> make_time_reply(size_t size) {
    std::vector <uint8_t> reply(size, 0xff);

    time_t t = time(nullptr);
    struct tm tm = *localtime(&t);

    int year = tm.tm_year + 1900;

    reply[0] = bcd(year / 100);
    reply[1] = bcd(year % 100);
    reply[2] = bcd(tm.tm_mon + 1);
    reply[3] = bcd(tm.tm_mday);
    reply[4] = bcd(tm.tm_hour);
    reply[5] = bcd(tm.tm_min);
    reply[6] = bcd(tm.tm_sec);
    reply[7] = 0;
    reply[8] = 0;
    reply[20] = 0;

    return reply;
}

static void handle_dt_call(Deci2Host* host, const DtMessage& msg, const DtCall& call) {
    // if (host->seen_dt.insert((msg.type << 16) | (msg.group << 8) | msg.command).second) {
    //     iris_debug(host, "dt call {} ({}.{}.{})", call.name, msg.type, msg.group, msg.command);
    // }

    if (!msg.type && msg.group == 0x0d && msg.command == 0x01) {
        reply_dt(host, msg, make_time_reply(call.reply_size));

        return;
    }

    reply_dt(host, msg, std::vector <uint8_t>(call.reply_size, 0));
}

static bool ee_read32(Deci2Host* host, uint32_t address, uint32_t* value) {
    if (!host->ee_ram || !host->ee_ram->buf) {
        return false;
    }

    size_t offset = address & 0x1fffffff;

    if ((offset & 3) || offset + 4 > host->ee_ram->size) {
        return false;
    }

    const uint8_t* p = host->ee_ram->buf + offset;

    *value = rd32(p);

    return true;
}

static bool find_pending_call(Deci2Host* host, const DtMessage& msg, uint32_t* reply_size) {
    if (!host->ee_opt || !host->ee_call_param) {
        return false;
    }

    uint32_t type, group, command;

    if (!ee_read32(host, host->ee_call_param + 0, &type) ||
        !ee_read32(host, host->ee_call_param + 4, &group) ||
        !ee_read32(host, host->ee_call_param + 8, &command)) {
        return false;
    }

    if (type != msg.type || group != msg.group || command != msg.command) {
        return false;
    }

    uint32_t node;

    if (!ee_read32(host, host->ee_opt + OPT_CALL_LIST, &node)) {
        return false;
    }

    for (uint32_t i = 0; node && i < CALL_DATA_MAX_WALK; i++) {
        uint32_t id;

        if (!ee_read32(host, node + CALL_DATA_ID, &id)) {
            return false;
        }

        if (id == msg.id) {
            return ee_read32(host, node + CALL_DATA_SIZE, reply_size);
        }

        if (!ee_read32(host, node + CALL_DATA_NEXT, &node)) {
            return false;
        }
    }

    return false;
}

static void handle_dt_print(Deci2Host* host, const DtMessage& msg) {
    for (size_t i = 0; i < msg.available; i++) {
        char c = (char)msg.payload[i];

        if (c == '\n') {
            if (host->dt_tty.size()) {
                iris_info(host, "EE app: {}", host->dt_tty);
            }

            host->dt_tty.clear();
        } else if (c >= 0x20 && c < 0x7f) {
            host->dt_tty += c;
        }
    }

    if (host->dt_tty.size()) {
        iris_info(host, "EE app: {}", host->dt_tty);

        host->dt_tty.clear();
    }
}

static std::string dump_bytes(const uint8_t* data, size_t size, size_t limit) {
    std::string bytes;

    for (size_t i = 0; i < size && i < limit; i++) {
        bytes += fmt::format("{:02x} ", data[i]);
    }

    return bytes;
}

static void handle_dt(Deci2Host* host, const uint8_t* data, size_t size) {
    if (size < HEADER_SIZE + DTT_HEADER_SIZE) {
        iris_warning(host, "Short dt packet ({} bytes)", size);

        return;
    }

    const uint8_t* dtt = data + HEADER_SIZE;

    DtMessage msg;

    msg.magic = dtt[0];
    msg.type = dtt[2] >> 4;
    msg.group = dtt[3];
    msg.command = dtt[5];
    msg.id = dtt[6];
    msg.size = ((uint32_t)dtt[8] << 24) | (dtt[9] << 16) | (dtt[10] << 8) | dtt[11];
    msg.payload = dtt + DTT_HEADER_SIZE;
    msg.available = size - HEADER_SIZE - DTT_HEADER_SIZE;

    if (msg.magic != DTT_MAGIC_REQUEST) {
        iris_warning(host, "dt packet with magic {:02x}", msg.magic);

        return;
    }

    if (!msg.type && !msg.group) {
        switch (msg.command) {
            // 0.0.6
            case DT_CMD_PRINT: {
                handle_dt_print(host, msg);
            } return;

            // 0.0.7
            case DT_CMD_VERSION: {
                iris_info(host, "EE app is connected");

                send_dt_event(host, DT_EVENT_INITIALIZE, { 1 });
            } return;

            // 0.0.9
            case DT_CMD_KEEPALIVE: {
                if (host->auto_home > 0 && !--host->auto_home) {
                    send_key(host, KEY_HOME, KEY_ACTION_PRESS);
                    send_key(host, KEY_HOME, KEY_ACTION_RELEASE);
                }
            } return;
        }
    }

    if (!msg.type && msg.group == DT_GROUP_EEGS && msg.command == DT_CMD_SERVICE_READY) {
        if (host->auto_home < 0) {
            host->auto_home = AUTO_HOME_KEEPALIVES;
        }

        return;
    }

    if (msg.type == 1 && msg.group == DT_GROUP_PICTURE && msg.command == DT_CMD_PICTURE_FADE) {
        if (msg.available >= 2) {
            send_dt_event(host, DT_EVENT_PICTURE_FADE_END, { msg.payload[1] });
        }

        return;
    }

    for (const DtCall& call : dt_calls) {
        if (call.type == msg.type && call.group == msg.group && call.command == msg.command) {
            handle_dt_call(host, msg, call);

            return;
        }
    }

    uint32_t key = (msg.type << 16) | (msg.group << 8) | msg.command;
    uint32_t reply_size;

    if (find_pending_call(host, msg, &reply_size)) {
        if (host->seen_dt.insert(key).second) {
            iris_warning(host, "Unknown dt call {}.{}.{} ({} bytes in, {} bytes out): {}", msg.type, msg.group, msg.command, msg.size, reply_size, dump_bytes(msg.payload, msg.available, 32));
        }

        reply_dt(host, msg, std::vector <uint8_t>(std::min <uint32_t>(reply_size, MAX_UNKNOWN_REPLY), 0));

        return;
    }

    if (!host->seen_dt.insert(key).second) {
        return;
    }

    iris_info(host, "Unhandled dt message {}.{}.{} ({} bytes): {}", msg.type, msg.group, msg.command, msg.size, dump_bytes(msg.payload, msg.available, 32));
}

static void handle_dcmp(Deci2Host* host, const Header& header, const uint8_t* data, size_t size) {
    if (size < HEADER_SIZE + DCMP_HEADER_SIZE) {
        return;
    }

    uint8_t type = data[8];
    uint8_t code = data[9];

    if (type == DCMP_TYPE_CONNECT && code == DCMP_CODE_CONNECTR) {
        host->connected = true;

        iris_info(host, "Connected to '{}'", (char)header.source);

        if (header.source == NODE_EE && host->boot_state == BOOT_IDLE) {
            start_boot(host);
        }

        return;
    }

    if (type == DCMP_TYPE_STATUS && code == DCMP_CODE_ROUTE) {
        if (size > HEADER_SIZE + DCMP_HEADER_SIZE && data[HEADER_SIZE + DCMP_HEADER_SIZE] == NODE_EE) {
            send_node_connect(host, NODE_EE);
        }

        return;
    }

    if (type == DCMP_TYPE_ECHO && code == DCMP_CODE_ECHO) {
        std::vector <uint8_t> reply(data, data + size);

        reply[6] = header.destination;
        reply[7] = header.source;
        reply[9] = DCMP_CODE_ECHOR;

        pif3::host_send(host->pif3, reply.data(), reply.size());

        return;
    }

    if (type == DCMP_TYPE_ERROR) {
        iris_warning(host, "DCMP error {} from '{}'", code, (char)header.source);

        return;
    }

    // iris_debug(host, "DCMP type={} code={} from '{}'", type, code, (char)header.source);
}

static void report_unknown(Deci2Host* host, const Header& header, const uint8_t* data, size_t size) {
    uint32_t key = ((uint32_t)header.protocol << 16) | (header.source << 8) | header.destination;

    if (!host->seen.insert(key).second) {
        return;
    }

    std::string bytes;

    for (size_t i = HEADER_SIZE; i < size && i < HEADER_SIZE + 24; i++) {
        bytes += fmt::format("{:02x} ", data[i]);
    }

    iris_info(host, "Unhandled protocol {:04x} '{}'->'{}' ({} bytes): {}", header.protocol, (char)header.source, (char)header.destination, size, bytes);
}

static void handle_packet(void* udata, const uint8_t* data, size_t size) {
    Deci2Host* host = (Deci2Host*)udata;

    Header header;

    header.length = rd16(data);
    header.protocol = rd16(data + 4);
    header.source = data[6];
    header.destination = data[7];

    if (header.destination != NODE_HOST) {
        iris_debug(host, "Packet for '{}' reached the host", (char)header.destination);
    }

    switch (header.protocol) {
        case PROTO_DCMP: handle_dcmp(host, header, data, size); break;
        case PROTO_EE_DBGP: handle_ee_dbgp(host, header, data, size); break;
        case PROTO_EE_KTTY: handle_ee_ktty(host, data, size); break;
        case PROTO_DT: handle_dt(host, data, size); break;
        default: report_unknown(host, header, data, size); break;
    }
}

Deci2Host* create(logger::Logger* logger, pif3::Pif3* pif3) {
    Deci2Host* host = new Deci2Host();

    host->logger = logger;
    host->logger_id = logger::register_source(logger, "deci2");
    host->pif3 = pif3;

    pif3::attach_host(pif3, handle_packet, host);

    reset(host);

    return host;
}

void reset(Deci2Host* host) {
    host->connected = false;
    host->boot_state = BOOT_IDLE;
    host->chunks.clear();
    host->next_chunk = 0;
    host->ee_opt = 0;
    host->ee_call_param = 0;
    host->auto_home = -1;
    host->ee_tty.clear();
    host->dt_tty.clear();
    host->seen.clear();
    host->seen_dt.clear();

    send_iop_connect(host);
}

void set_fs(Deci2Host* host, memfs::Fs* fs) {
    host->fs = fs;
}

void set_ee_ram(Deci2Host* host, ram::Ram* ee_ram) {
    host->ee_ram = ee_ram;
}

void send_key(Deci2Host* host, uint8_t key, uint8_t action) {
    send_dt_event(host, DT_EVENT_KEY, { 0, KEY_FLAG_STARTUP, key, action, 0, 0 });
}

void destroy(Deci2Host* host) {
    if (host->pif3) {
        pif3::attach_host(host->pif3, nullptr, nullptr);
    }

    delete host;
}

}
