// IW4's own diagnostics in the runtime log, as mw2-ps5's src/hooks/engine_log.rs: the engine reports through
// Com_Error and Com_Printf, both printf-style, so hooking them turns the title's internal reasons for giving up into
// log lines. Com_Error is always logged (as a warning, so the default log keeps it); the chattier Com_Printf only with
// mw2mp_engine_log. Written for System Link: a joining console made the host's server shut down ("Server
// Disconnected" on both, 19 Dec) and the reason was only in the engine's console.
//
// TU6 default_mp.xex (mw2-ps5 src/title.toml, [mp.tu6]): Com_Error sub_82281FA0 (r3 = level, r4 = format, varargs
// from r5), Com_Printf sub_8227F448 (r3 = channel, r4 = format, varargs from r5). Multiplayer only. The line is made
// before the original runs: Com_Error does not come back.

#if !(defined(MW2_CAMPAIGN) && MW2_CAMPAIGN)

#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/system/xmemory.h>

REXCVAR_DEFINE_BOOL(mw2mp_engine_log, false, "MW2",
                    "Log the engine's console output (Com_Printf) at info level; Com_Error is always logged");

REX_EXTERN(__imp__sub_82281FA0);  // Com_Error
REX_EXTERN(__imp__sub_8227F448);  // Com_Printf

namespace {

constexpr size_t kMaxText = 1024;

void AppendGuestString(uint8_t* base, uint32_t address, std::string& out) {
  if (!address) {
    out += "(null)";
    return;
  }
  const char* s = reinterpret_cast<const char*>(rex::memory::GuestPtr(base, address));
  for (size_t i = 0; s[i] && out.size() < kMaxText; ++i) out += s[i];
}

// A printf-style format in guest memory; its integer and pointer arguments are r5..r10. The engine's messages use
// no flags, width or precision worth honouring; a float argument (in an FPR) prints as <f>.
std::string Format(const PPCContext& ctx, uint8_t* base, uint32_t format) {
  if (!format) return "(null format)";
  const uint64_t args[] = {ctx.r5.u64, ctx.r6.u64, ctx.r7.u64, ctx.r8.u64, ctx.r9.u64, ctx.r10.u64};
  size_t used = 0;
  std::string out;
  const char* f = reinterpret_cast<const char*>(rex::memory::GuestPtr(base, format));
  for (size_t i = 0; f[i] && out.size() < kMaxText; ++i) {
    if (f[i] != '%') {
      if (f[i] != '\n') out += f[i];
      continue;
    }
    if (f[i + 1] == '%') {
      out += '%';
      ++i;
      continue;
    }
    size_t j = i + 1;
    while (f[j] && !std::string_view("diuxXcsfgeEp").contains(f[j])) ++j;
    if (!f[j]) break;
    const char conversion = f[j];
    i = j;
    if (conversion == 'f' || conversion == 'g' || conversion == 'e' || conversion == 'E') {
      out += "<f>";
      continue;
    }
    if (used >= std::size(args)) {
      out += "<arg spilled>";
      continue;
    }
    const uint32_t value = static_cast<uint32_t>(args[used++]);
    char number[24];
    switch (conversion) {
      case 's':
        AppendGuestString(base, value, out);
        break;
      case 'c':
        out += static_cast<char>(value);
        break;
      case 'd':
      case 'i':
        std::snprintf(number, sizeof(number), "%d", static_cast<int32_t>(value));
        out += number;
        break;
      case 'u':
        std::snprintf(number, sizeof(number), "%u", value);
        out += number;
        break;
      default:  // x, X, p
        std::snprintf(number, sizeof(number), conversion == 'X' ? "%X" : "%x", value);
        out += number;
        break;
    }
  }
  return out;
}

}  // namespace

REX_HOOK_RAW(sub_82281FA0) {
  REXLOG_WARN("[engine] Com_Error({}): {}", ctx.r3.u32, Format(ctx, base, ctx.r4.u32));
  __imp__sub_82281FA0(ctx, base);
}

REX_HOOK_RAW(sub_8227F448) {
  if (REXCVAR_GET(mw2mp_engine_log)) {
    REXLOG_INFO("[engine] ({}) {}", ctx.r3.u32, Format(ctx, base, ctx.r4.u32));
  }
  __imp__sub_8227F448(ctx, base);
}

#endif
