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

#include <string>

#include "rpc.hpp"

namespace iris::iop::rpc {

const char* get_server(uint32_t id) {
    switch (id) {
        case 0x80000001: return "FILEIO";
        case 0x80000003: return "IOP heap alloc (FILEIO)";
        case 0x80000006: return "LOADFILE";
        case 0x80000100: return "PADMAN";
        case 0x80000101: return "PADMAN ext";
        case 0x80000400: return "MCSERV";
        case 0x80000592: return "CDVD Init (CDVDFSV)";
        case 0x80000593: return "CDVD S commands (CDVDFSV)";
        case 0x80000595: return "CDVD N commands (CDVDFSV)";
        case 0x80000597: return "CDVD SearchFile (CDVDFSV)";
        case 0x8000059A: return "CDVD Disk Ready (CDVDFSV)";
        case 0x80000701: return "LIBSD Remote (SDRDRV)";
        case 0x80000901: return "MTAP Port Open (MTAPMAN)";
        case 0x80000902: return "MTAP Port Close (MTAPMAN)";
        case 0x80000903: return "MTAP Get Connection (MTAPMAN)";
        case 0x80000904: return "MTAP Unknown (MTAPMAN)";
        case 0x80000905: return "MTAP Unknown (MTAPMAN)";
        case 0x80000C00: return "RMMAN";
        case 0x80000C01: return "RMMAN2";
        case 0x80000C02: return "RMMANX";
        case 0x80001400: return "EYETOY";
    }

    return "<unknown>";
}

char* decode_packet(logger::Logger* logger, size_t logger_id, iop::Iop* iop, char* buf, size_t size, uint32_t* data) {
    std::string text;

    struct sif_cmd_header* hdr = (struct sif_cmd_header*)data;

    switch (hdr->cid) {
        case 0x80000000: text = "rpc: ChangeSaddr: "; break;
        case 0x80000001: text = "rpc: SetSreg: "; break;
        case 0x80000002: {
            struct sif_init_pkt* init = (struct sif_init_pkt*)data;

            text = fmt::format("rpc: Init (opt={})", init->header.opt);
        } break;
        case 0x80000003: text = "rpc: Reboot: "; break;
        case 0x80000008: text = "rpc: RequestEnd: "; break;
        case 0x80000009: {
            struct sif_rpc_bind_pkt* bind = (struct sif_rpc_bind_pkt*)data;

            const char* server = get_server(bind->sid);

            text = fmt::format("rpc: Bind ({})", server);
        } break;
        case 0x8000000A: {
            struct sif_rpc_call_pkt* call = (struct sif_rpc_call_pkt*)data;

            uint32_t sid = iop::read32(iop, call->server);

            text = fmt::format("rpc: Call Server={:08x} Func={:08x}", sid, call->number);

            if (sid == 0x01470201) {
                text += fmt::format(" ReadBackupRam Func={:08x} SendSize={} PktAddr={:08x}",
                    call->number,
                    call->send_size,
                    call->pkt_addr
                );
            }

            if (sid == 0x01470200) {
                text += fmt::format(" WriteBackupRam Func={:08x} SendSize={} PktAddr={:08x}",
                    call->number,
                    call->send_size,
                    call->pkt_addr
                );
            }

            if (sid == 0x14799) {
                struct MODULE_99_PACKET {
                    uint8_t type;
                    uint8_t unknown[4];
                    uint8_t command;
                    uint8_t data[0x39];
                    uint8_t checksum;
                };

                switch (call->number) {
                    case 0x02000000: logger::log(logger, logger::Level::DEBUG, logger_id, "link: RPC ReceiveData"); break;
                    case 0x03004002: {
                        if (call->send_size < sizeof(MODULE_99_PACKET)) {
                            logger::log(logger, logger::Level::DEBUG, logger_id, "link: RPC SendData with short packet ({} bytes)", call->send_size);

                            break;
                        }

                        MODULE_99_PACKET packet;
                        uint8_t* bytes = (uint8_t*)&packet;

                        for (uint32_t i = 0; i < sizeof(packet); i++) {
                            bytes[i] = iop::read8(iop, call->pkt_addr + i);
                        }

                        logger::log(logger, logger::Level::DEBUG, logger_id, "link: RPC SendData(type={}, command={:02x})", packet.type,
                            packet.command);
                    } break;
                    case 0x08000000: logger::log(logger, logger::Level::DEBUG, logger_id, "link: RPC CheckOnline"); break;
                    default: logger::log(logger, logger::Level::DEBUG, logger_id, "link: RPC LINK_{:08x}", call->number); break;
                }
            }
        } break;
        case 0x8000000C: text = "rpc: GetOtherData"; break;
        default: return NULL;
    }

    snprintf(buf, size, "%s", text.c_str());

    return buf;
}

// 80000000h Change SADDR
// 80000001h Set SREG
// 80000002h SIFCMD Init
// 80000003h Reboot IOP
// 80000008h Request End
// 80000009h Bind
// 8000000Ah Call
// 8000000Ch Get other data

// 0x80000001 "FILEIO"
// 0x80000003 "IOP heap alloc (FILEIO)"
// 0x80000006 "LOADFILE"
// 0x80000100 "PADMAN"
// 0x80000101 "PADMAN ext"
// 0x80000400 "MCSERV"
// 0x80000592 "CDVD Init (CDVDFSV)"
// 0x80000593 "CDVD S commands (CDVDFSV)"
// 0x80000595 "CDVD N commands (CDVDFSV)"
// 0x80000597 "CDVD SearchFile (CDVDFSV)"
// 0x8000059A "CDVD Disk Ready (CDVDFSV)"
// 0x80000701 "LIBSD Remote (SDRDRV)"
// 0x80000901 "MTAP Port Open (MTAPMAN)"
// 0x80000902 "MTAP Port Close (MTAPMAN)"
// 0x80000903 "MTAP Get Connection (MTAPMAN)"
// 0x80000904 "MTAP Unknown (MTAPMAN)"
// 0x80000905 "MTAP Unknown (MTAPMAN)"
// 0x80001400 "EYETOY"

}
