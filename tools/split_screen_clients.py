#!/usr/bin/env python3
"""Split screen with more than four clients, so Bot Warfare's bots fill a map beside the players (CoD Xe's
SetSplitscreenClientLimits, src/game/iw4/mp_tu6/components/patches.cpp; the same change as mw2-ps5's
xtask/src/patch_generated.rs).

A split screen server has four clients: three instructions of TU6 multiplayer load 4 where a game of another kind
reads sv_maxclients. They are made to load 18, the most a game of any kind has; mw2mp_split_screen_clients.cpp then
sets sv_maxclients as SV_SpawnServer starts (mw2mp_splitscreen_clients, default 18; 4 = stock).

  split_screen_clients.py --fix   [--gen mw2mp/generated/default_mp]   change the generated code (idempotent)
  split_screen_clients.py --check [--gen ...]                          fail unless all three are changed
"""
import argparse
import pathlib
import re
import sys

MARK = " // MW2NX: split screen clients (tools/split_screen_clients.py)"
CHANGES = [
    # 0x82188B50 CL_AllocatePerLocalClientMemory: each view's client-state history.
    ("sub_82188A58", "// li r28,4", "r28.s64 = 4;", "r28.s64 = 18;"),
    # 0x822BF8E8 SV_AllocateClientMemory: the server hunk's room for clients.
    ("sub_822BF890", "// li r11,4", "ctx.r11.s64 = 4;", "ctx.r11.s64 = 18;"),
    # 0x822BF734 SV_Startup: the clients the server allocates.
    ("sub_822BF6B0", "// li r8,4", "ctx.r8.s64 = 4;", "ctx.r8.s64 = 18;"),
]


def function_span(text, name):
    start = text.find(f"DEFINE_REX_FUNC({name})")
    if start < 0:
        return None
    nxt = re.compile(r"^DEFINE_REX_FUNC\(", re.M).search(text, start + 1)
    return start, (nxt.start() if nxt else len(text))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    mode = ap.add_mutually_exclusive_group(required=True)
    mode.add_argument("--fix", action="store_true")
    mode.add_argument("--check", action="store_true")
    ap.add_argument("--gen", default=str(pathlib.Path(__file__).resolve().parent.parent / "mw2mp/generated/default_mp"))
    a = ap.parse_args()
    files = sorted(pathlib.Path(a.gen).glob("*_recomp.*.cpp"))
    if not files:
        sys.exit(f"{a.gen}: no generated code")
    bad = 0
    for func, comment, stmt, new in CHANGES:
        hits = []
        for f in files:
            text = f.read_text()
            span = function_span(text, func)
            if span:
                hits.append((f, text, span))
        if len(hits) != 1:
            print(f"{func}: defined in {len(hits)} files, expected 1"); bad += 1; continue
        f, text, (s, e) = hits[0]
        body = text[s:e]
        done = f"{comment}\n\t{new}{MARK}"
        if done in body:
            print(f"{func}: changed"); continue
        want = f"{comment}\n\t{stmt}\n"
        if body.count(want) != 1:
            print(f"{func}: '{comment}' / '{stmt}' found {body.count(want)} times, expected 1"); bad += 1; continue
        if a.check:
            print(f"{func}: NOT changed (run --fix)"); bad += 1; continue
        body = body.replace(want, done + "\n")
        f.write_text(text[:s] + body + text[e:])
        print(f"{func}: {stmt} -> {new} ({f.name})")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
