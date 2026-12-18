/*
 * Guest memory on the Switch 2 (kaiHEN): the RexGm API of guest_memory_switch.h
 * over one flat arena.
 *
 * Why the Switch 1 core cannot run here
 *
 * guest_memory_switch.cpp builds the 360's mirrors out of code-memory aliases
 * (svcMapProcessCodeMemory 0x77, svcSetProcessMemoryPermission 0x73,
 * svcMapProcessMemory 0x74, svcUnmapProcessMemory 0x75) and commits and
 * protects pages through faults. Under kaiHEN a homebrew may call only the SVCs
 * the loader hints: 0x01-0x29, 0x2C-0x2D, 0x32-0x36 and 0x80 (logged on our
 * console, 18 Dec 2026: 007c33fffffffffe / 0 / 1). The first call outside them
 * ends the process at once, with no exception and no crash report of ours; it
 * ended right after RexGmInit, at the first commit. Faults are not handed to the
 * program either (a deliberate one left no trace), so nothing may depend on one.
 *
 * The design (that of irolup/rexglue-skate3-nx2 and aw-nx2)
 *
 * The heap is most of the console's memory. The guest's address space is one
 * zeroed block of it, REX_S2_ARENA_SIZE bytes (rex/platform.h): guest virtual
 * and the xex image at their own offsets, physical memory after them. The
 * mirrored ranges are not views: every access folds them (rex_s2_fold_delta),
 * the generated code through REX_PHYS_HOST_OFFSET and the runtime through
 * Memory::TranslateVirtual and rex::memory::GuestPtr. Everything is committed
 * and read-write from the start; commit, decommit and protect only answer yes.
 * What protection used to give (the GPU's write watch) has to come from
 * elsewhere.
 */

#if defined(__SWITCH2__)

#include "guest_memory_switch.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <rex/platform.h>

extern "C" {
#include <switch2/memory/heap.h>
}

extern "C" void RexBootMark(const char* what);  // switch_crash_hooks.c (MW2SW2 boot checkpoints)

namespace {

constexpr size_t kAlign = 0x200000;  // 2 MB: the kernel maps an aligned block with large pages

uint8_t* g_block = nullptr;  // what malloc returned (never freed while the game runs)
uint8_t* g_base = nullptr;   // the arena, 2 MB aligned
size_t g_size = 0;

bool InArena(uint64_t addr, size_t len) {
  const uint64_t b = reinterpret_cast<uint64_t>(g_base);
  return g_base && addr >= b && addr - b <= g_size && len <= g_size - (addr - b);
}

}  // namespace

extern "C" {

uint8_t* RexGmInit(size_t size) {
  (void)size;  // the Xenia window is 4.5 GB; the arena is what the fold needs
  if (g_base) return g_base;

  char line[160];
  std::snprintf(line, sizeof line, "gm2: heap %llu MB, %llu MB free; arena %llu MB",
                (unsigned long long)(heapGetTotalSize() >> 20),
                (unsigned long long)(heapGetFreeSize() >> 20),
                (unsigned long long)(REX_S2_ARENA_SIZE >> 20));
  RexBootMark(line);

  // malloc and the alignment by hand: libounce serves a memalign beyond 64 KB
  // from a small pool of at most 128 MB, not from the arena holding the rest of
  // the heap (aw-nx2, runtime/switch/guest_memory_switch.cpp).
  g_block = static_cast<uint8_t*>(std::malloc(size_t(REX_S2_ARENA_SIZE) + kAlign));
  if (!g_block) {
    RexBootMark("gm2: malloc of the arena FAILED");
    return nullptr;
  }
  g_base = reinterpret_cast<uint8_t*>((reinterpret_cast<uintptr_t>(g_block) + kAlign - 1) &
                                      ~uintptr_t(kAlign - 1));
  g_size = size_t(REX_S2_ARENA_SIZE);
  // The heap held the loader's and the menu's data: the guest expects zeroes.
  std::memset(g_base, 0, g_size);

  std::snprintf(line, sizeof line, "gm2: arena at %p, zeroed; %llu MB free after it", (void*)g_base,
                (unsigned long long)(heapGetFreeSize() >> 20));
  RexBootMark(line);
  return g_base;
}

void RexGmShutdown(void) {
  std::free(g_block);
  g_block = nullptr;
  g_base = nullptr;
  g_size = 0;
}

uint8_t* RexGmBase(void) { return g_base; }

size_t RexGmSize(void) { return g_size; }

bool RexGmWindowToOffset(uint64_t window_address, size_t* offset_out) {
  if (!InArena(window_address, 1)) return false;
  if (offset_out) *offset_out = size_t(window_address - reinterpret_cast<uint64_t>(g_base));
  return true;
}

// The arena has no views: Memory::Initialize does not map any (REX_ARENA_MEMORY).
bool RexGmAddView(uint8_t* base, size_t offset, size_t length) {
  (void)offset;
  return InArena(reinterpret_cast<uint64_t>(base), length);
}

// All of it is committed and zeroed from the start. Like the desktop SDK,
// nothing is discarded on decommit: the guest may read a page it decommitted.
bool RexGmCommit(size_t offset, size_t length, RexGmAccess access) {
  (void)access;
  return g_base && offset <= g_size && length <= g_size - offset;
}

bool RexGmDecommit(size_t offset, size_t length) {
  (void)offset;
  (void)length;
  return g_base != nullptr;
}

bool RexGmFaultIn(uint64_t window_address) {
  (void)window_address;
  return false;  // never a fault to resolve
}

// No page protection: every page stays read-write.
bool RexGmProtect(uint8_t* address, size_t length, RexGmAccess access, RexGmAccess* out_old) {
  (void)address;
  (void)length;
  (void)access;
  if (out_old) *out_old = REX_GM_WRITE;
  return g_base != nullptr;
}

bool RexGmQueryProtect(uint8_t* address, size_t* length, RexGmAccess* out_access) {
  if (!InArena(reinterpret_cast<uint64_t>(address), 1)) {
    if (length) *length = 0;
    return false;
  }
  if (length) {
    const size_t left = g_size - size_t(reinterpret_cast<uint64_t>(address) - reinterpret_cast<uint64_t>(g_base));
    if (*length == 0 || *length > left) *length = left;
  }
  if (out_access) *out_access = REX_GM_WRITE;
  return true;
}

// The arena is always accessible: it is its own shadow.
void* RexGmShadowFor(uint64_t window_address) {
  return InArena(window_address, 1) ? reinterpret_cast<void*>(window_address) : nullptr;
}

void* RexGmShadowRange(uint64_t window_address, size_t length) {
  return InArena(window_address, length) ? reinterpret_cast<void*>(window_address) : nullptr;
}

size_t RexGmCommittedBytes(void) { return g_size; }

size_t RexGmMappedBytes(void) { return g_size; }

int RexGmProtectionMode(void) { return 0; }

uint32_t RexGmLastResult(void) { return 0; }

}  // extern "C"

#endif  // __SWITCH2__
