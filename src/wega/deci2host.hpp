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

/*  wega/deci2host.h - Sony WEGA HVX SF board (DECI2 host) HLE

    Notes: The SF board is a Linux thing that is connected to the EG board
           as a DECI2 host (debug control), they talk through PIF3 (see pif3.hpp)
           it serves files and implements a service-based architecture for the
           EG using a custom protocol called dt. 

           Serving files through host0 would require supporting the DECI2FILE
           protocol but I just implemented file passing through my IOMAN HLE
           instead (it's much easier)

           DECI2 header
           ------------
           Offset   Description
           00h      Packet length (including the header)
           02h      Reserved
           04h      Protocol
           06h      Source node ('H'-host 'I'-IOP 'E'-EE)
           07h      Destination node

           Protocols:
           Id       Description
           0001h    DCMP (connect, status, echo, error)
           021Fh    EE kernel TTY
           0230h    EE debugger (DBGP)
           E000h    dt

           Boot process
           ------------
           The EG bootrom is most likely based on TOOL stuff, the kernel
           defaults to boot mode 2 which makes the EE wait for a debugger
           to connect after hw setup, this includes PIF3 init.

           While that's happening, the SF board is brought up and a number
           of things happen:

           1. SF board sends DCMP CONNECT to the IOP
           2. IOP reports 'E' (EE) as reachable (DCMP STATUS ROUTE)
           3. SF board sends DCMP CONNECT to the EE
           4. EE replies with CONNECTR
           5. SF board uploads main.elf through WRMEM/WRMEMR
           6. SF board sends DBGP RUN

           Then main.elf starts, loads a bunch of REL (ERX) modules, and
           starts talking to the SF board through dt messages

           dt header
           ---------
           Dt messages have a 12 byte header right after the DECI2 header

           Offset   Description
           00h      Magic, A7h request, B7h reply
           01h      0
           02h      Type (<< 4)
           03h      Group
           04h      0
           05h      Command/Event ID
           06h      Message ID
           07h      0
           08h-0Bh  Payload size (big endian)

           System messages
           ---------------
           Msg      Description
           0.0.6    Debug printf
           0.0.7    Version.
           0.0.9    Keepalive
           0.20.16  Service ready

           Calls/sends
           -----------
           The app sends messages with either dtCall, which waits for a
           reply, or dtSend, which doesn't. Problem is they look exactly the
           same, and replying to a send crashes the EE

           Figuring out which messages were calls/sends was basically just a
           bunch of trial and error, both the EG side and the SF side know what
           they are but there's nothing for us in the header that can set them apart

           Worth nothing that main.elf isn't stripped so I was able to extract
           some symbols, g_alarmParam was particularly useful because it points
           to the type/group/command of the currently executing call, made it
           a lot easier to track which calls/sends were failing

           Returning zeroes is ok for most calls, except e.g. GetTime (0.13.1)

           Events
           ------
           The host can send events to the app at any time, these have magic A7h,
           type 5, group 0. I was able to figure out a number of them:

           Event    Description
           2        Reconnect
           3        Shutdown
           4        Initialize
           30       Remote key
           70       PlayBGM (?)
           71       StopBGM (?)
           73       Picture fade end

           Remote
           -------
           Key event payload:

           Offset   Description
           00h      0
           01h      Startup flag (has to be 01h)
           02h      Key code
           03h      Action (0-release 1-press 2-repeat)
           04h-05h  0

           Key      Description
           00h      Home, opens/closes the XMB
           04h-07h  Up, right, down, left
           0Ch      Triangle (options)
           0Dh      Circle (enter)
           0Eh      Cross (back)
           20h      SCR
           21h-2Ch  Digits 1 to 12
           38h-3Bh  Blue, red, green, yellow

           At startup the menu isn't even visible by default, the TV
           probably sends a home key event after init
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "logger.hpp"
#include "pif3.hpp"
#include "shared/memfs.hpp"
#include "shared/ram.hpp"

namespace iris::wega::deci2host {

inline constexpr size_t HEADER_SIZE = 8;
inline constexpr size_t DCMP_HEADER_SIZE = 4;
inline constexpr size_t DBGP_HEADER_SIZE = 8;
inline constexpr size_t MAX_PACKET_SIZE = 0x3e0;

inline constexpr uint16_t PROTO_DCMP = 0x0001;
inline constexpr uint16_t PROTO_EE_KTTY = 0x021f;
inline constexpr uint16_t PROTO_EE_DBGP = 0x0230;
inline constexpr uint16_t PROTO_DT = 0xe000;

inline constexpr uint8_t NODE_HOST = 'H';
inline constexpr uint8_t NODE_IOP = 'I';
inline constexpr uint8_t NODE_EE = 'E';

inline constexpr uint8_t DCMP_TYPE_CONNECT = 0;
inline constexpr uint8_t DCMP_TYPE_ECHO = 1;
inline constexpr uint8_t DCMP_TYPE_STATUS = 2;
inline constexpr uint8_t DCMP_TYPE_ERROR = 3;

inline constexpr uint8_t DCMP_CODE_CONNECT = 0;
inline constexpr uint8_t DCMP_CODE_CONNECTR = 1;
inline constexpr uint8_t DCMP_CODE_ECHO = 0;
inline constexpr uint8_t DCMP_CODE_ECHOR = 1;
inline constexpr uint8_t DCMP_CODE_CONNECTED = 0;
inline constexpr uint8_t DCMP_CODE_ROUTE = 4;

inline constexpr uint8_t DBGP_TYPE_WRMEM = 0x0a;
inline constexpr uint8_t DBGP_TYPE_WRMEMR = 0x0b;
inline constexpr uint8_t DBGP_TYPE_BREAKR = 0x15;
inline constexpr uint8_t DBGP_TYPE_RUN = 0x18;
inline constexpr uint8_t DBGP_TYPE_RUNR = 0x19;

inline constexpr size_t DTT_HEADER_SIZE = 12;
inline constexpr uint8_t DTT_MAGIC_REQUEST = 0xa7;
inline constexpr uint8_t DTT_MAGIC_REPLY = 0xb7;
inline constexpr uint8_t DTT_TYPE_EVENT = 5;

inline constexpr uint8_t DT_CMD_PRINT = 6;
inline constexpr uint8_t DT_CMD_VERSION = 7;
inline constexpr uint8_t DT_CMD_KEEPALIVE = 9;

inline constexpr uint8_t DT_EVENT_RECONNECT = 2;
inline constexpr uint8_t DT_EVENT_SHUTDOWN = 3;
inline constexpr uint8_t DT_EVENT_INITIALIZE = 4;
inline constexpr uint8_t DT_EVENT_KEY = 30;
inline constexpr uint8_t DT_EVENT_PICTURE_FADE_END = 73;

inline constexpr uint8_t DT_GROUP_EEGS = 0x14;
inline constexpr uint8_t DT_CMD_SERVICE_READY = 0x10;
inline constexpr uint8_t DT_GROUP_PICTURE = 0x07;
inline constexpr uint8_t DT_CMD_PICTURE_FADE = 0x0f;

inline constexpr int AUTO_HOME_KEEPALIVES = 2;

inline constexpr uint8_t KEY_HOME = 0x00;
inline constexpr uint8_t KEY_UP = 0x04;
inline constexpr uint8_t KEY_RIGHT = 0x05;
inline constexpr uint8_t KEY_DOWN = 0x06;
inline constexpr uint8_t KEY_LEFT = 0x07;
inline constexpr uint8_t KEY_OPTIONS = 0x0c;
inline constexpr uint8_t KEY_ENTER = 0x0d;
inline constexpr uint8_t KEY_BACK = 0x0e;
inline constexpr uint8_t KEY_DIGIT_1 = 0x21;
inline constexpr uint8_t KEY_DIGIT_10 = 0x2a;
inline constexpr uint8_t KEY_BLUE = 0x38;
inline constexpr uint8_t KEY_RED = 0x39;
inline constexpr uint8_t KEY_GREEN = 0x3a;
inline constexpr uint8_t KEY_YELLOW = 0x3b;
inline constexpr uint8_t KEY_NONE = 0xff;

inline constexpr uint8_t KEY_ACTION_RELEASE = 0;
inline constexpr uint8_t KEY_ACTION_PRESS = 1;
inline constexpr uint8_t KEY_ACTION_REPEAT = 2;
inline constexpr uint8_t KEY_FLAG_STARTUP = 1;

inline constexpr uint8_t DBGP_ALIGN_WORD = 2;
inline constexpr size_t DBGP_MEM_HEADER_SIZE = 0xc;
inline constexpr size_t DBGP_RUN_SIZE = 0x14;
inline constexpr size_t WRMEM_CHUNK = 0x3c0;

inline constexpr uint64_t EE_BOOT_RUN_EELOAD = 0x2;

inline constexpr const char* MAIN_ELF_PATH = "sony/bin/main.elf";

inline constexpr uint32_t OPT_CALL_LIST = 0x13c;
inline constexpr uint32_t CALL_DATA_ID = 0x00;
inline constexpr uint32_t CALL_DATA_SIZE = 0x10;
inline constexpr uint32_t CALL_DATA_NEXT = 0x98;
inline constexpr uint32_t CALL_DATA_MAX_WALK = 64;
inline constexpr uint32_t MAX_UNKNOWN_REPLY = 0x1000;
inline constexpr uint32_t SECTION_SYMTAB = 2;

enum BootState {
    BOOT_IDLE,
    BOOT_LOADING,
    BOOT_RUNNING,
    BOOT_DONE
};

struct Chunk {
    uint32_t address;
    std::vector <uint8_t> data;
};

struct Deci2Host {
    pif3::Pif3* pif3 = nullptr;
    memfs::Fs* fs = nullptr;
    ram::Ram* ee_ram = nullptr;

    bool connected = false;

    int boot_state = BOOT_IDLE;
    std::vector <Chunk> chunks;
    size_t next_chunk = 0;
    uint32_t entry = 0;
    uint32_t ee_opt = 0;
    uint32_t ee_call_param = 0;

    int auto_home = -1;

    std::string ee_tty;
    std::string dt_tty;

    std::set <uint32_t> seen;
    std::set <uint32_t> seen_dt;

    logger::Logger* logger = nullptr;
    size_t logger_id = 0;
};

Deci2Host* create(logger::Logger* logger, pif3::Pif3* pif3);
void reset(Deci2Host* host);
void set_fs(Deci2Host* host, memfs::Fs* fs);
void set_ee_ram(Deci2Host* host, ram::Ram* ee_ram);
void send_key(Deci2Host* host, uint8_t key, uint8_t action);
void destroy(Deci2Host* host);

}
