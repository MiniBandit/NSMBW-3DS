#!/usr/bin/env python3
"""Icon and banner for quick updates, drawn here from plain shapes: an update is given
to other people, so nothing in it may come from the game. They say that the real ones
come at the first start (source/homeart.h). Usage: plainart.py outdir"""
import os
import sys
import wave

from PIL import Image, ImageDraw, ImageFont

BLUE, GOLD, WHITE = (24, 62, 120), (255, 196, 46), (255, 255, 255)


def main():
    out = sys.argv[1]
    icon = Image.new("RGB", (48, 48), BLUE)
    d = ImageDraw.Draw(icon)
    d.rounded_rectangle((3, 3, 44, 44), 8, outline=GOLD, width=2)
    d.text((24, 13), "NSMB", font=ImageFont.load_default(11), fill=WHITE, anchor="mm")
    d.text((24, 25), "OPEN", font=ImageFont.load_default(12), fill=GOLD, anchor="mm")
    d.text((24, 36), "ONCE", font=ImageFont.load_default(12), fill=GOLD, anchor="mm")
    icon.save(os.path.join(out, "icon.png"))
    ban = Image.new("RGBA", (256, 128), (0, 0, 0, 0))
    d = ImageDraw.Draw(ban)
    d.rounded_rectangle((6, 20, 249, 107), 14, fill=BLUE + (255,), outline=GOLD + (255,), width=3)
    d.text((128, 43), "NSMBW 3DS", font=ImageFont.load_default(30), fill=WHITE, anchor="mm")
    d.text((128, 70), "Placeholder icon", font=ImageFont.load_default(17), fill=GOLD, anchor="mm")
    d.text((128, 90), "Open once to get the real one", font=ImageFont.load_default(15), fill=GOLD, anchor="mm")
    ban.save(os.path.join(out, "banner.png"))
    with wave.open(os.path.join(out, "banner.wav"), "wb") as f:      # silent
        f.setnchannels(2)
        f.setsampwidth(2)
        f.setframerate(22050)
        f.writeframes(bytes(22050 * 4 // 2))


if __name__ == "__main__":
    main()
