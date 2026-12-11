// license:MIT
// copyright-holders:Lisandro Alarcon (Allkern)

/**
 * @file iop_dis.h
 * @brief Disassembler for MIPS R3000A (IOP) compatible code
 * @author Allkern (https://github.com/allkern)
 */

#pragma once
#include "logger.hpp"

namespace iris::iop::dis {

struct Dis {
    uint32_t addr;
    int print_address;
    int print_opcode;
    int hex_memory_offset;
};

/** @brief Disassemble a single opcode, printing to a buffer and
 *         optionally taking in a pointer to a disassembler state
 *         struct
 *
 *  @param buf pointer to a char buffer
 *  @param size size of `buf` in bytes
 *  @param opcode opcode to disassemble
 *  @param state optional pointer to disassembler state struct
 *         (pass NULL if not required)
 *  @returns `buf`
 */
char* disassemble(char* buf, size_t size, uint32_t opcode, Dis* state);

}
