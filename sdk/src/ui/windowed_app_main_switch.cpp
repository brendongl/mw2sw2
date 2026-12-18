/**
 * @file        ui/windowed_app_main_switch.cpp
 * @brief       Entry point for windowed applications on Nintendo Switch
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#include <vector>
#include <algorithm>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>

#include <cstdio>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ui/windowed_app.h>
#include <rex/ui/windowed_app_context_switch.h>

// Only the syscall header: switch.h drags typedefs that collide with rex.
extern "C" {
#include <switch/types.h>
#include <switch.h>
// libnx runtime internals used for the exit below.
extern u32 __nx_applet_exit_mode;
NX_NORETURN void __libnx_exit(int rc);
void RexBootMark(const char* what);  // switch_crash_hooks.c (MW2SW2 boot checkpoints)
}

namespace {

// Returning from main is not a clean exit for this runtime on Switch. libnx
// never runs .fini_array, so static destructors do not run, and any thread
// owned by a global object (the TimerQueue dispatcher, and in a title the
// guest, GPU and audio threads) outlives the NRO. hbloader then loads hbmenu
// into the same process while those threads still own stacks aliased out of
// the heap, and hbmenu data-aborts on the first heap page it touches (seen on
// console with uiprobe; the Atmosphere report showed the TimerQueue thread
// still waiting in TimerThreadMain). The process has to end instead, which
// takes every thread down with it.
//
// Ending it directly is not right either: svcExitProcess, with or without
// __appExit first, is reported by the system as "closed because an error
// occurred", with no crash report (seen on console). An application must ask
// the system to close it. libnx does that when __nx_applet_exit_mode is 1: its
// applet cleanup installs _appletExitProcess as the exit function, which sends
// ISelfController::Exit and sleeps until the system terminates the process
// (read from libnx's _appletCleanup in the linked binary). __libnx_exit runs
// that path after closing the services, without returning to hbloader.
[[noreturn]] void ExitProcess(int result) {
  RexBootMark(result ? "ExitProcess: failure" : "ExitProcess: 0");
  REXLOG_INFO("Switch: exiting process ({})", result);
  rex::FlushLogging();
  std::fflush(nullptr);
  __nx_applet_exit_mode = 1;
  __libnx_exit(result);
}

}  // namespace

int main(int argc, char* argv[]) {
  // Emulators (Ryujinx 1.1.1403) start NROs with null argv
  // entries, and the command-line parser strlen()s every one of them (null
  // dereference in rex::cvar::Init). Keep only real strings; hbloader on the
  // console always passes argv[0] = the NRO path.
  std::vector<char*> args;
  args.push_back((argc > 0 && argv && argv[0]) ? argv[0] : const_cast<char*>("rexglue"));
  for (int i = 1; argv && i < argc; i++) {
    if (argv[i]) {
      args.push_back(argv[i]);
    }
  }
  args.push_back(nullptr);
  argc = static_cast<int>(args.size()) - 1;
  argv = args.data();

  RexBootMark("main: start");
#if defined(__SWITCH2__)
  {
    // Which SVCs the loader lets this process call. kaiHEN ends the process at the first call outside this
    // list, with no exception and no crash report of ours (aw-nx2 runtime/switch/guest_memory_switch.cpp).
    u64 hinted[3] = {};
    for (unsigned svc = 0; svc < 0xC0; svc++)
      if (envIsSyscallHinted(svc)) hinted[svc / 64] |= 1ull << (svc % 64);
    char line[160];
    snprintf(line, sizeof line, "svc hints 00-3f %016llx 40-7f %016llx 80-bf %016llx; 73 %d 74 %d 75 %d 77 %d",
             (unsigned long long)hinted[0], (unsigned long long)hinted[1], (unsigned long long)hinted[2],
             envIsSyscallHinted(0x73), envIsSyscallHinted(0x74), envIsSyscallHinted(0x75), envIsSyscallHinted(0x77));
    RexBootMark(line);
    if (FILE* probe = fopen("sdmc:/switch/mw2mp/svc_probe", "rb")) {
      fclose(probe);
      RexBootMark("svc_probe: clean exit before any runtime set-up");
      return 0;
    }
  }
#endif
  auto remaining = rex::cvar::Init(argc, argv);
  rex::cvar::ApplyEnvironment();
  rex::InitLoggingEarly();
  RexBootMark("main: cvars + early logging");

  int result;
  {
    rex::ui::SwitchWindowedAppContext app_context;
    if (!app_context.Initialize()) {
      RexBootMark("main: app_context.Initialize FAILED");
      ExitProcess(EXIT_FAILURE);
    }

    RexBootMark("main: app_context ok");
    std::unique_ptr<rex::ui::WindowedApp> app = rex::ui::GetWindowedAppCreator()(app_context);

    // Match remaining positional args to the app's expected options.
    const auto& option_names = app->GetPositionalOptions();
    std::map<std::string, std::string> parsed;
    size_t count = std::min(remaining.size(), option_names.size());
    for (size_t i = 0; i < count; ++i) {
      parsed[option_names[i]] = remaining[i];
    }
    app->SetParsedArguments(std::move(parsed));

    RexBootMark("main: OnInitialize start");
    const bool initialized = app->OnInitialize();
    RexBootMark(initialized ? "main: OnInitialize ok" : "main: OnInitialize FAILED");
    if (!initialized) {
      REXLOG_ERROR("Switch: app initialization failed");
    }
    result = initialized ? app_context.RunMainMessageLoop() : EXIT_FAILURE;

    app->InvokeOnDestroy();
  }
  ExitProcess(result);
}
