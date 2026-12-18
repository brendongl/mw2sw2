// Unsigned fastfiles in multiplayer, for the menus MW2NX/MW2SW2 rebuild from the player's own files
// (tools/build_menus.sh: the main menu without Xbox LIVE and Download Content, Game Setup's BOTS screen, the logo's
// "MULTIPLAYER WITH BOTS"). The same gate as mw2-ps5's src/hooks/unsigned_fastfiles.rs.
//
// A fastfile's first eight bytes say whether it is signed (IWff0100, every file on the disc and in the title update)
// or not (IWffu100, any file rebuilt by someone else). The loader starts a file's stream through DB_AuthLoadInit,
// which has both paths: a signature is checked, an unsigned stream is inflated as it is. But multiplayer's
// DB_StartStream, handed whether the file is signed, goes straight to its error for an unsigned one: "Dirty disk",
// XamShowDirtyDiscErrorUI and the console's disc read error screen (seen on the Switch 2, 19 Dec).
//
// This makes the call the gate skips, for an unsigned file whose zone mw2mp_unsigned_zones names (by default the two
// the menu build writes). A signed file takes the title's own path, signature check included; an unsigned file of
// another name still gets the title's error. Nothing checks what is inside an allowed file: the loader takes a zone's
// sizes, offsets and scripts as they come, so only files built from the player's own (tools/build_menus.sh) belong
// under those names.
//
// TU6 default_mp.xex (mw2-ps5 src/title.toml, [mp.tu6]): DB_StartStream sub_821B0958 (r3 = signed), DB_AuthLoadInit
// sub_821AFA10 (r3 = the stream, DB_Load + 52; r4 = 0, no signature; r5 = the zone's name), the loader's state at
// 0x82678600 (+0 the file being read, its zone name at +8). Multiplayer only.

#if !(defined(MW2_CAMPAIGN) && MW2_CAMPAIGN)

#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/system/xmemory.h>

REXCVAR_DEFINE_STRING(mw2mp_unsigned_zones, "ui_mp,patch_mp", "MW2",
                      "Zones whose unsigned fastfile (IWffu100) the loader takes, comma-separated; empty = none, as "
                      "the stock game (the menu build of tools/build_menus.sh writes ui_mp and patch_mp)")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

REX_EXTERN(__imp__sub_821B0958);  // DB_StartStream
REX_EXTERN(__imp__sub_821AFA10);  // DB_AuthLoadInit (call only)

namespace {

constexpr uint32_t kDbLoad = 0x82678600u;

std::string ZoneName(uint8_t* base) {
  const uint32_t file = rex::memory::load_and_swap<uint32_t>(rex::memory::GuestPtr(base, kDbLoad));
  if (!file) {
    return {};
  }
  const char* name = rex::memory::GuestPtr<const char*>(base, file + 8);
  return std::string(name, strnlen(name, 64));
}

bool Allowed(const std::string& zone) {
  static const std::string list = REXCVAR_GET(mw2mp_unsigned_zones);
  std::string_view rest = list;
  while (!rest.empty()) {
    const size_t comma = rest.find(',');
    const std::string_view item = rest.substr(0, comma);
    if (!item.empty() && item == zone) {
      return true;
    }
    if (comma == std::string_view::npos) {
      break;
    }
    rest.remove_prefix(comma + 1);
  }
  return false;
}

}  // namespace

REX_HOOK_RAW(sub_821B0958) {
  const bool is_signed = ctx.r3.u32 != 0;
  if (is_signed) {
    __imp__sub_821B0958(ctx, base);
    return;
  }
  const std::string zone = ZoneName(base);
  if (!Allowed(zone)) {
    REXLOG_WARN("fastfiles: {} is unsigned and not in mw2mp_unsigned_zones", zone);
    __imp__sub_821B0958(ctx, base);
    return;
  }
  const PPCContext saved = ctx;
  const uint32_t file = rex::memory::load_and_swap<uint32_t>(rex::memory::GuestPtr(base, kDbLoad));
  ctx.r3.u64 = kDbLoad + 52;
  ctx.r4.u64 = 0;
  ctx.r5.u64 = uint64_t(file + 8);
  __imp__sub_821AFA10(ctx, base);  // DB_AuthLoadInit, call only
  if (ctx.r3.u32 == 0) {
    REXLOG_INFO("fastfiles: {} is unsigned (allowed by mw2mp_unsigned_zones)", zone);
    const uint64_t result = ctx.r3.u64;
    ctx = saved;
    ctx.r3.u64 = result;
    return;
  }
  // The stream would not start: the title's own error, as for a signed file.
  ctx = saved;
  ctx.r3.u64 = 0;
  __imp__sub_821B0958(ctx, base);
}

#endif
