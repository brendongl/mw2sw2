#!/usr/bin/env python3
"""Build MW2NX/MW2SW2's menus from the player's own TU6 fastfiles (nothing of the game is in this repo).

  - main menu (update/patch_mp.ff): SPLIT SCREEN, SYSTEM LINK, OPTIONS; Xbox LIVE, Download Content (and its badge)
    and the campaign's Main Menu entry hidden, focus on Split Screen.
  - ui_mp.ff: the logo (logo_cod2) with "MULTIPLAYER WITH BOTS" under MODERN WARFARE, and Game Setup's Xbox LIVE
    Unlocks entry as BOTS, which opens settings_bots (Number of Bots, Difficulty, Teams: Bot Warfare's dvars, with
    mods/bot_warfare/mp.cfg's defaults).

The fastfile editing is mw2-ps5's mapport (github.com/brendongl/mw2-ps5) with mw2-ps5-switch-menus.patch applied
(MW2_MENUS_TARGET=switch). The rebuilt files are unsigned (IWffu100); mw2mp_unsigned_fastfiles.cpp lets the loader take
these two zones. Output is the player's own game data: install it, never publish it.

  build_menus.py --mw2ps5 /path/to/mw2-ps5 --game GAME_DIR --update UPDATE_DIR --out OUT_DIR
     GAME_DIR holds ui_mp.ff (the disc's), UPDATE_DIR patch_mp.ff (title update 6's).
     Install: OUT_DIR/ui_mp.ff -> <game>/ui_mp.ff, OUT_DIR/patch_mp.ff -> <update>/patch_mp.ff (keep the originals).
"""
import argparse
import os
import pathlib
import subprocess

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

HERE = pathlib.Path(__file__).resolve().parent
SUBTITLE = "MULTIPLAYER WITH BOTS"


def tools(mw2ps5: pathlib.Path):
    env = os.environ.copy()
    env["LIBRARY_PATH"] = str(mw2ps5 / "ps5/out/host-libs")
    subprocess.run(["cargo", "+1.97.1", "build", "--release", "-p", "mw2-mapport", "--example", "ps5_prompts",
                    "--example", "ps5_menus"], cwd=mw2ps5, env=env, check=True)
    bin_dir = mw2ps5 / "target/release/examples"
    return bin_dir / "ps5_prompts", bin_dir / "ps5_menus"


def logo(rgba: bytes, size) -> Image.Image:
    """logo_cod2 (1024x256) with the subtitle: Michroma, tracked, centred under the wordmark, in the wordmark's pale
    green core and green glow, with its scanlines."""
    base = Image.frombytes("RGBA", size, rgba)
    w, h = size
    font = ImageFont.truetype(str(HERE / "Michroma-Regular.ttf"), 23)
    track = 5
    adv = [font.getlength(c) for c in SUBTITLE]
    width = sum(adv) + track * (len(SUBTITLE) - 1)
    x = int(505 - width / 2)
    mask = Image.new("L", size, 0)
    d = ImageDraw.Draw(mask)
    for c, a in zip(SUBTITLE, adv):
        d.text((x, 172), c, font=font, fill=255, stroke_width=1, stroke_fill=255)
        x += a + track
    g1 = mask.filter(ImageFilter.GaussianBlur(3))
    g2 = mask.filter(ImageFilter.GaussianBlur(8))
    glow = Image.new("RGBA", size, (95, 157, 101, 0))
    glow.putalpha(ImageChops.add(g1, g2.point(lambda v: int(v * 0.7))))
    scan = Image.new("L", size, 255)
    sd = ImageDraw.Draw(scan)
    for y in range(0, h, 3):
        sd.line([(0, y), (w, y)], fill=210)
    core = Image.new("RGBA", size, (232, 240, 225, 0))
    core.putalpha(ImageChops.multiply(mask, scan))
    return Image.alpha_composite(base, Image.alpha_composite(glow, core))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--mw2ps5", type=pathlib.Path, required=True)
    ap.add_argument("--game", type=pathlib.Path, required=True)
    ap.add_argument("--update", type=pathlib.Path, required=True)
    ap.add_argument("--out", type=pathlib.Path, required=True)
    a = ap.parse_args()
    out = a.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    prompts, menus = tools(a.mw2ps5.resolve())
    ui = (a.game / "ui_mp.ff").resolve()
    patch = (a.update / "patch_mp.ff").resolve()
    for f in (ui, patch):
        if f.read_bytes()[:8] != b"IWff0100":
            raise SystemExit(f"{f}: not a signed TU6 fastfile (the original is needed, not a rebuilt one)")

    run = lambda *args: subprocess.check_output([str(prompts), *map(str, args)], text=True)
    nodes = [line.split("\t") for line in run(ui).splitlines()]
    found = [n for n, t, s in nodes if t == "GfxImage" and s == "logo_cod2"]
    if len(found) != 1:
        raise SystemExit(f"logo_cod2: {len(found)} images")
    raw = out / "logo_cod2.orig.rgba"
    w, h, _ = map(int, run(ui, found[0], raw).split())
    if (w, h) != (1024, 256):
        raise SystemExit(f"logo_cod2 is {w}x{h}, expected 1024x256")
    new = logo(raw.read_bytes(), (w, h))
    (out / "logo_cod2.rgba").write_bytes(new.tobytes())
    (out / "images.tsv").write_text(f"logo_cod2\t{out / 'logo_cod2.rgba'}\n")
    print(run(ui, "replace", out / "images.tsv", out / "ui_mp.logo.ff"), end="")

    env = dict(os.environ, MW2_MENUS_TARGET="switch")
    print(subprocess.check_output([str(menus), "ui", str(out / "ui_mp.logo.ff"), str(out / "ui_mp.ff")], env=env,
                                  text=True), end="")
    print(subprocess.check_output([str(menus), "patch", str(patch), str(out / "patch_mp.ff")], env=env, text=True),
          end="")
    for f in ("ui_mp.logo.ff", "logo_cod2.orig.rgba", "logo_cod2.rgba", "images.tsv"):
        (out / f).unlink()
    print(f"done: {out / 'ui_mp.ff'} and {out / 'patch_mp.ff'} (unsigned; the player's own data, not for publishing)")


if __name__ == "__main__":
    main()
