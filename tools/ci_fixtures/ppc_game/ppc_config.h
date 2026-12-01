// CI fixture — NOT game content, NOT from any disc.
// Compile-only stand-in for a real HeroesRecomp ppc/ tree: empty guest
// functions and empty tables, so the full engine link path (sh_ppc ->
// libmain.so, arm64 PIC) is exercised in CI without the game.
// Values are arbitrary; nothing here can boot a DOL.
#pragma once
#define PPC_CONFIG_DOL_SIZE 0u
#define PPC_CONFIG_DOL_HASH 0x0ull
#define PPC_CONFIG_ENTRY 0x80000000u
#define PPC_CONFIG_FUNC_COUNT 21u
