#!/usr/bin/env python3
"""
mksprites.py - render the game's own 3D character models into 2D sprite
frames for the 3DS build (player small/big, walking enemy, grow power-up).

Models and skeletal animations come from the extracted disc (Object/*.arc),
are posed with their CHR0 animations (tools/brres.py) and drawn with a small
software rasteriser (tools/render.py) at 4x, then downscaled.

Writes under --outdir (default build/gen, gitignored - derived from the game):
    spr_sheet.png    power-of-two sheet of 64x64 cells (feet at the
                     bottom centre of each cell, facing right)
    spr_meta.h       cell indices per animation
    sprites.S        embeds spr.t3x
    (tex3ds converts spr_sheet.png to spr.t3x; the Makefile embeds it)

Usage:
    python3 tools/mksprites.py [--outdir DIR]
"""

import argparse
import math
import os
import sys

import numpy as np
from PIL import Image

from u8 import read_archive
from brres import Brres, Model, Chr0
from render import TexCache, render, rot_y

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OBJ = "extracted/files/Object"
CELL = 64
SS = 4                     # supersampling


def load(arcname, member):
    arc, blob = read_archive(os.path.join(OBJ, arcname))
    return Brres(arc.get(member).read(blob))


def outline(img):
    """Add a 1 px dark outline around opaque pixels (reads well on 3DS)."""
    a = np.array(img)
    alpha = a[..., 3] > 0
    grow = np.zeros_like(alpha)
    for dy in (-1, 0, 1):
        for dx in (-1, 0, 1):
            grow |= np.roll(np.roll(alpha, dy, 0), dx, 1)
    edge = grow & ~alpha
    a[edge] = (24, 16, 16, 255)
    return Image.fromarray(a)


def frame(parts, tc, px_per_unit, yaw=90, lift=0.0):
    """Render one frame into a CELLxCELL image, feet at the bottom centre.
    Rendered at SS x size and averaged down with premultiplied alpha, so the
    edges stay soft without a dark fringe."""
    big = CELL * SS
    scale = px_per_unit * SS
    # camera centre so that model y=0 sits 2 px above the cell bottom
    cy = (big / 2 - 2 * SS) / scale
    img = render(parts, tc, (big, big), scale, (0, cy - lift), rot_y(yaw)).astype(np.float32)
    a = img[..., 3:4] / 255.0
    pm = np.concatenate([img[..., :3] * a, a * 255.0], -1)
    pm = pm.reshape(CELL, SS, CELL, SS, 4).mean((1, 3))
    al = pm[..., 3:4] / 255.0
    rgb = np.where(al > 0, pm[..., :3] / np.maximum(al, 1e-6), 0)
    out = np.concatenate([rgb, pm[..., 3:4]], -1)
    out[..., 3] = np.where(out[..., 3] < 24, 0, out[..., 3])
    return Image.fromarray(np.clip(out, 0, 255).astype(np.uint8))


def model_parts(br, name, anim=None, f=0.0):
    m = Model(br, name)
    W = m.world_mats(anim.local(m, f)) if anim else m.world_mats()
    return [(list(m.triangles(W)), m.mat_tex, m.mat_alpha, m.mat_wrap)]


def bottom_lift(parts, yaw):
    """Lift that puts the model's lowest point on the cell's feet line."""
    R = rot_y(yaw)
    ys = [(R @ np.array([p[0], p[1], p[2] if len(p) > 2 else 0.0, 1.0]))[1]
          for part in parts for _, tri, _ in part[0] for p, _ in tri]
    return -min(ys) if ys else 0.0


def obj_frames(arcname, member, model, px, yaws=(0,), anim=None, nframes=1,
               grounded=True):
    """Frames of an object model: one per yaw, or nframes of an animation."""
    br = load(arcname, member)
    tc = TexCache([br])
    out = []
    if isinstance(anim, tuple):   # first animation the archive has
        have = br.groups.get("AnmChr(NW4R)", {})
        anim = next((x for x in anim if x in have), None)
    a = Chr0(br, anim) if anim else None
    if a:
        for i in range(nframes):
            parts = model_parts(br, model, a, a.frames * i / nframes)
            lift = bottom_lift(parts, yaws[0]) if grounded else 0.0
            out.append(frame(parts, tc, px, yaw=yaws[0], lift=lift))
    else:
        parts = model_parts(br, model)
        for y in yaws:
            lift = bottom_lift(parts, y) if grounded else 0.0
            out.append(frame(parts, tc, px, yaw=y, lift=lift))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--outdir", default=None)
    args = ap.parse_args()
    os.chdir(ROOT)
    outdir = args.outdir or os.path.join(ROOT, "build", "gen")
    os.makedirs(outdir, exist_ok=True)

    mario = load("Mario.arc", "model.brres")
    anims = load("P_rcha.arc", "model.brres")
    tc = TexCache([mario])
    cells = []          # PIL images in sheet order
    meta = {}

    def add(name, imgs):
        meta[name] = (len(cells), len(imgs))
        cells.extend(imgs)

    # small and big use the same mesh proportions; the game scales them
    def tex_variant(mt, v):
        """player_body.0 -> player_body.<v> (1 = fire, 2 = ice colours)."""
        return {k: (t[:-1] + v if t and t.startswith("player_") and t[-2:-1] == "." else t)
                for k, t in mt.items()}

    for size, bm, hm, PLAYER_PX, var in (("SMALL", "SMB_model", "SMH_model", 0.9, "0"),
                                         ("BIG", "MB_model", "MH_model", 1.2, "0"),
                                         ("FIRE", "MB_model", "MH_model", 1.2, "1")):
        body, head = Model(mario, bm), Model(mario, hm)
        face = body.bone_by_name["face_1"]
        bmt, hmt = tex_variant(body.mat_tex, var), tex_variant(head.mat_tex, var)

        def pose(anim, f):
            a = Chr0(anims, anim)
            W = body.world_mats(a.local(body, f % max(a.frames, 1)))
            return [(list(body.triangles(W)), bmt, body.mat_alpha, body.mat_wrap),
                    (list(head.triangles({0: W[face.index]})), hmt, head.mat_alpha, head.mat_wrap)]

        def strip(anim, n):
            a = Chr0(anims, anim)
            return [frame(pose(anim, a.frames * i / n), tc, PLAYER_PX) for i in range(n)]

        add(f"P_{size}_WAIT", [frame(pose("wait", 0), tc, PLAYER_PX)])
        add(f"P_{size}_WALK", strip("walk", 8))
        add(f"P_{size}_RUN", strip("run", 8))
        a = Chr0(anims, "jump")
        add(f"P_{size}_JUMP", [frame(pose("jump", a.frames - 1), tc, PLAYER_PX)])
        a = Chr0(anims, "jump2")
        add(f"P_{size}_FALL", [frame(pose("jump2", a.frames - 1), tc, PLAYER_PX)])
        add(f"P_{size}_DEAD", [frame(pose("dead", 0), tc, PLAYER_PX * 0.75, yaw=0)])

    # walking enemy
    kur = load("kuribo.arc", "kuribo.brres")
    ktc = TexCache([kur])
    km = Model(kur, "kuribo")
    kw = Chr0(kur, "walk")
    ENEMY_PX = 1.15
    imgs = []
    for i in range(4):
        W = km.world_mats(kw.local(km, kw.frames * i / 4))
        imgs.append(frame([(list(km.triangles(W)), km.mat_tex, km.mat_alpha, km.mat_wrap)], ktc, ENEMY_PX, yaw=20))
    add("E_WALK", imgs)
    W = km.world_mats(kw.local(km, 0))
    flat = frame([(list(km.triangles(W)), km.mat_tex, km.mat_alpha, km.mat_wrap)], ktc, ENEMY_PX, yaw=20)
    fa = flat.resize((CELL, CELL // 3), Image.LANCZOS)
    squash = Image.new("RGBA", (CELL, CELL))
    squash.alpha_composite(fa, (0, CELL - CELL // 3))
    add("E_SQUASH", [squash])

    # grow power-up
    kin = load("I_kinoko.arc", "I_kinoko.brres")
    itc = TexCache([kin])
    im = Model(kin, "I_kinoko")
    add("ITEM_GROW", [frame([(list(im.triangles(im.world_mats())), im.mat_tex, im.mat_alpha, im.mat_wrap)],
                            itc, 1.15, yaw=0)])
    green = {k: t.replace("I_kinoko.0", "I_kinoko.1") for k, t in im.mat_tex.items()}
    add("ITEM_1UP", [frame([(list(im.triangles(im.world_mats())), green, im.mat_alpha, im.mat_wrap)], itc, 1.15, yaw=0)])

    # course objects (models from the disc, posed / spun)
    add("COIN", obj_frames("obj_coin.arc", "obj_coin.brres", "obj_coin", 1.2,
                           yaws=(0, 35, 65, 35)))
    add("RED_COIN", obj_frames("obj_coin.arc", "obj_coin.brres", "obj_coin_red", 1.2,
                               yaws=(0, 35, 65, 35)))
    add("STAR_COIN", obj_frames("star_coin.arc", "star_coin.brres", "star_coinA", 1.2,
                                yaws=(0, 35, 65, 35)))
    add("KOOPA_WALK", obj_frames("nokonokoA.arc", "nokonokoA.brres", "nokonokoA", 1.15,
                                 yaws=(65,), anim="walkA", nframes=4))
    add("SHELL", obj_frames("nokonokoA.arc", "nokonokoA.brres", "nokonoko_shell", 1.15,
                            yaws=(0, 90, 180, 270)))
    add("PIRANHA", obj_frames("pakkun.arc", "pakkun.brres", "pakkun", 1.15,
                              yaws=(20,), anim="attack", nframes=4))
    add("ITEM_FIRE", obj_frames("I_fireflower.arc", "I_fireflower.brres", "I_fireflower", 1.15,
                                yaws=(0,)))
    add("ITEM_STAR", obj_frames("I_star.arc", "I_star.brres", "I_star", 1.15,
                                yaws=(0, 30, 0, -30)))
    add("SPRING", obj_frames("jump_step.arc", "jump_step.brres", "jump_step", 1.2,
                             yaws=(0,)))
    add("SPRING_BLOCK", obj_frames("block_jump.arc", "block_jump.brres", "block_jumpA", 1.5,
                                   yaws=(0,)))
    add("POW", obj_frames("block_pow.arc", "block_pow.brres", "block_pow", 1.5,
                          yaws=(0,)))
    add("DRYBONES", obj_frames("karon.arc", "karon.brres", "karon", 1.15,
                               yaws=(65,), anim="walk", nframes=4))
    add("DRYBONES_DOWN", obj_frames("karon.arc", "karon.brres", "karon", 1.15,
                                    yaws=(65,), anim="down", nframes=1))
    add("DOOR", obj_frames("obj_door.arc", "obj_door.brres", "obj_doorA", 1.25, yaws=(0,)))
    add("DOOR_TOWER", obj_frames("obj_door_torideboss.arc", "obj_door_torideboss.brres",
                                 "obj_door_torideboss", 1.05, yaws=(0,)))
    add("DOOR_CASTLE", obj_frames("obj_door_shiroboss.arc", "obj_door_shiroboss.brres",
                                  "obj_door_shiroboss", 1.05, yaws=(0,)))
    add("DOOR_GHOST", obj_frames("obj_door_obake.arc", "obj_door_obake.brres",
                                 "obj_obake_door", 1.25, yaws=(0,)))
    add("RED_RING", obj_frames("red_ring.arc", "red_ring.brres", "red_ring", 1.4,
                               yaws=(0, 30, 60, 30)))
    add("CHEEP", obj_frames("pukupuku.arc", "pukupuku.brres", "pukupuku", 1.4,
                            yaws=(90,), anim="swim", nframes=4))
    add("CHEEP_SPINY", obj_frames("pukupuku_toge.arc", "pukupuku_toge.brres", "pukupuku_toge",
                                  1.4, yaws=(90,), anim="swim", nframes=4))
    add("THWOMP", obj_frames("dossun.arc", "dossun.brres", "dossun", 1.3, yaws=(0,)))
    add("HAMMERBRO", obj_frames("bros.arc", "bros.brres", "bros", 1.15,
                                yaws=(60,), anim="walk", nframes=4))
    add("HAMMERBRO_THROW", obj_frames("bros.arc", "bros.brres", "bros", 1.15,
                                      yaws=(60,), anim="throw", nframes=1))
    add("HAMMER", obj_frames("bros.arc", "bros.brres", "bros_hammer", 1.3,
                             yaws=(0,)))
    # moving platforms: left end, middle, right end (16 units each), gold / silver
    for col, arc_ in (("GOLD", "lift_han_wood"), ("SILVER", "lift_han_stone")):
        for part in ("L", "M", "R"):
            add(f"PLAT_{col}_{part}", obj_frames(arc_ + ".arc", arc_ + ".brres",
                                                 f"{arc_}_{part}", 1.5, yaws=(0,)))
    for part in ("mouth", "body", "root"):
        add(f"CANNON_{part.upper()}", obj_frames("houdai.arc", "houdai.brres", f"houdai_{part}",
                                                1.5, yaws=(0,)))
    add("BULLET", obj_frames("killer.arc", "killer.brres", "killer", 1.4, yaws=(90,),
                             grounded=True))
    add("BOO", obj_frames("teresa.arc", "teresa.brres", "teresaA", 1.3, yaws=(20,),
                          anim=("wait",), nframes=2))
    add("BOO_SHY", obj_frames("teresa.arc", "teresa.brres", "teresaA", 1.3, yaws=(20,),
                              anim=("shay_teresaA",), nframes=1))
    add("PODOBOO", obj_frames("bubble.arc", "bubble.brres", "bubble", 1.6, yaws=(0, 20)))
    add("SPINY", obj_frames("togezo.arc", "togezo.brres", "togezo", 1.5, yaws=(65,),
                            anim=("walk",), nframes=4))
    add("BUZZY", obj_frames("met.arc", "met.brres", "met", 1.5, yaws=(65,),
                            anim=("walk",), nframes=4))
    add("BUZZY_SHELL", obj_frames("met.arc", "met.brres", "met_shell", 1.5, yaws=(0, 90, 180, 270)))
    # mushroom platforms: skinny (1 tile) and thick (2 tiles) caps, and stems
    for part in ("L", "M", "R"):
        add(f"MUSH_S_{part}", obj_frames("obj_kinoko.arc", "obj_kinoko.brres",
                                         f"obj_kinoko_s_{part}", 1.5, yaws=(0,)))
        add(f"MUSH_T_{part}", obj_frames("obj_kinoko.arc", "obj_kinoko.brres",
                                         f"obj_kinoko_{part}", 1.5, yaws=(0,)))
    add("MUSH_STEM_TOP", obj_frames("lift_kinoko_yoko.arc", "lift_kinoko_yoko.brres",
                                    "lift_kinoko_yoko_kuki_T", 1.5, yaws=(0,)))
    add("MUSH_STEM", obj_frames("lift_kinoko_yoko.arc", "lift_kinoko_yoko.brres",
                                "lift_kinoko_yoko_kuki_U", 1.5, yaws=(0,)))
    # stone tower blocks: 9-slice pieces (16 units each)
    for part in ("L1", "L2", "L3", "M1", "M2", "M3", "M4", "R1", "R2", "R3"):
        add(f"TB_{part}", obj_frames("lift_zen_toride.arc", "lift_zen_toride.brres",
                                     f"lift_zen_toride_{part}", 1.5, yaws=(0,)))
    # Koopaling bosses (towers and castles)
    for boss in ("larry", "wendy", "iggy", "lemmy", "morton", "roy", "ludwig"):
        B = boss.upper()
        arcn, brn = boss + ".arc", boss + ".brres"
        add(f"BOSS_{B}_WAIT", obj_frames(arcn, brn, boss, 1.15, yaws=(35,),
                                         anim=("demo_battleA_wait", "wait"), nframes=2))
        add(f"BOSS_{B}_JUMP", obj_frames(arcn, brn, boss, 1.15, yaws=(35,),
                                         anim=("jumpA", "jump_st"), nframes=1))
        add(f"BOSS_{B}_HURT", obj_frames(arcn, brn, boss, 1.15, yaws=(35,),
                                         anim="damage", nframes=1))
        add(f"BOSS_{B}_SHELL", obj_frames(arcn, brn, boss + "_shell", 1.3, yaws=(0, 90)))
    add("MIDWAY", obj_frames("middle_flag.arc", "middle_flag.brres", "middle_flag", 0.75,
                             yaws=(0,), anim="wait", nframes=1))

    # pack
    n = len(cells)
    cols = 16
    rows = math.ceil(n / cols)
    w = 1 << math.ceil(math.log2(cols * CELL))
    h = 1 << math.ceil(math.log2(rows * CELL))
    sheet = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    for i, c in enumerate(cells):
        sheet.paste(c, ((i % cols) * CELL, (i // cols) * CELL))
    sheet.save(os.path.join(outdir, "spr_sheet.png"))
    with open(os.path.join(outdir, "spr_meta.h"), "w") as f:
        f.write("// generated by tools/mksprites.py - do not edit\n#pragma once\n"
                f"#define SPR_SHEET_W {w}\n#define SPR_SHEET_H {h}\n"
                f"#define SPR_COLS {cols}\n#define SPR_CELL {CELL}\n")
        for name, (first, count) in meta.items():
            f.write(f"#define SPR_{name} {first}\n#define SPR_{name}_N {count}\n")
    rel = os.path.relpath(os.path.join(outdir, "spr.t3x"), ROOT)
    with open(os.path.join(outdir, "sprites.S"), "w") as f:
        f.write("// generated by tools/mksprites.py - do not edit\n"
                "\t.section .rodata\n\t.align\t4\n"
                "\t.globl\tspr_t3x\n\t.globl\tspr_t3x_end\n"
                f"spr_t3x:\n\t.incbin \"{rel}\"\nspr_t3x_end:\n")
    print(f"sprites: {n} frames -> {w}x{h} sheet")
    return 0


if __name__ == "__main__":
    sys.exit(main())
