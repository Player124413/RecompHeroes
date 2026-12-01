// CI fixture — NOT game content, NOT from any disc.
// Mirrors the table the recompiler emits into ppc_func_mapping.cpp: one empty
// (but non-null-relevant) mapping table and no relocatable modules.
#include "ppc_recomp_shared.h"

extern const PPCFuncMapping g_ppc_func_mappings[] = {{0, nullptr}};
extern const PPCRelModule g_ppc_rel_modules[] = {{0, 0, 0, 0, nullptr, nullptr}};
