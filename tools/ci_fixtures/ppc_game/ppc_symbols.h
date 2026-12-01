// CI fixture — NOT game content, NOT from any disc.
#pragma once
#include <cstdint>
#define SH_SYM_SelectThread 0x80000000u
struct PPCSymbolName {
    uint32_t address;
    uint32_t end;
    const char* name;
};
inline const PPCSymbolName g_ppc_symbol_names[] = {{0x80000000u, 0x80000004u, "SelectThread"},
                                                   {0, 0, nullptr}};
