// Split screen with more than four clients, so Bot Warfare's bots fill a map beside the players, as CoD Xe has it
// (src/game/iw4/mp_tu6/components/patches.cpp, SetSplitscreenClientLimits) and as mw2-ps5 does
// (src/hooks/split_screen_clients.rs).
//
// A split screen server has four clients: three instructions load 4 where a game of another kind reads sv_maxclients,
// and split screen leaves sv_maxclients at 4. tools/split_screen_clients.py makes those instructions load 18 in the
// generated code (room for as many clients as any game has); this sets sv_maxclients as SV_SpawnServer starts, before
// CL_AllocatePerLocalClientMemory caches it, when the splitscreen dvar is on. Multiplayer only: the campaign's
// functions at these addresses are others.
//
// TU6 default_mp.xex: SV_SpawnServer sub_822C0AC0, Dvar_GetBool sub_8230DBD8 (r3 = name; returns the bool in r3),
// Dvar_SetIntByName sub_8230F9A0 (r3 = name, r4 = value), as mw2-ps5's src/title.toml names them.

#if !(defined(MW2_CAMPAIGN) && MW2_CAMPAIGN)

#include <cstdint>
#include <cstring>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/system/xmemory.h>

REXCVAR_DEFINE_INT32(mw2mp_splitscreen_clients, 18, "MW2",
                     "Clients a split screen server has: 4 (stock, no room for bots) to 18 (bots fill the map)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

REX_EXTERN(__imp__sub_822C0AC0);  // SV_SpawnServer
REX_EXTERN(sub_8230DBD8);         // Dvar_GetBool (call only)
REX_EXTERN(sub_8230F9A0);         // Dvar_SetIntByName (call only)

namespace {

constexpr int32_t kStock = 4;
constexpr int32_t kMost = 18;

int32_t Clients() {
  static const int32_t clients = [] {
    const int32_t asked = REXCVAR_GET(mw2mp_splitscreen_clients);
    if (asked < kStock || asked > kMost) {
      REXLOG_WARN("split screen: mw2mp_splitscreen_clients is 4 to 18, not {}; using 18", asked);
      return kMost;
    }
    return asked;
  }();
  return clients;
}

}  // namespace

// SV_SpawnServer(server, mapIsPreloaded, savegame, cheats): the dvars first, from a frame of our own below the
// caller's stack (the two names live there too), every register put back before the game's own code runs.
REX_HOOK_RAW(sub_822C0AC0) {
  const int32_t clients = Clients();
  if (clients != kStock) {
    const PPCContext saved = ctx;
    const uint32_t frame = (ctx.r1.u32 - 0x400) & ~0xFu;
    const uint32_t split_name = frame + 0x200;
    const uint32_t max_name = frame + 0x220;
    std::memcpy(rex::memory::GuestPtr(base, split_name), "splitscreen", sizeof("splitscreen"));
    std::memcpy(rex::memory::GuestPtr(base, max_name), "sv_maxclients", sizeof("sv_maxclients"));
    ctx.r1.u64 = frame;
    ctx.r3.u64 = split_name;
    sub_8230DBD8(ctx, base);  // Dvar_GetBool, call only
    const bool split = (ctx.r3.u32 & 0xFF) != 0;
    if (split) {
      ctx.r1.u64 = frame;
      ctx.r3.u64 = max_name;
      ctx.r4.u64 = uint64_t(uint32_t(clients));
      sub_8230F9A0(ctx, base);  // Dvar_SetIntByName, call only
      REXLOG_INFO("split screen: the server has {} clients", clients);
    }
    ctx = saved;
  }
  __imp__sub_822C0AC0(ctx, base);
}

#endif
