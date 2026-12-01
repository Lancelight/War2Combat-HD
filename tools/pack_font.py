"""Build HUD glyph references and a display atlas from the installed Remaster."""
import argparse
from pathlib import Path
import struct
from PIL import Image, ImageDraw, ImageFont

def build(data, output, dialog=False):
    scale = 6
    atlas = Image.new("RGB", (256 * scale, 256 * scale))
    records = []
    for size, filename in enumerate(("font12x.fnt",) if dialog else ("font10x.fnt", "font6.fnt")):
        # Rasterize a whole line at one em size with the typeface's native bearings.
        font = ImageFont.truetype(str(data / "Font/BLQ55.ttf"), 78 if dialog else (46 if size else 68))
        baseline = (12 if dialog else (7 if size else 10))*scale
        native = (data / "Art" / filename).read_bytes()
        for code in range(33, 127):
            if size and chr(code) not in "0123456789/":
                continue
            start = struct.unpack_from("<I", native, 8 + (code - 32) * 4)[0]
            if not start:
                continue
            w, h = native[start:start + 2]
            pixels = bytearray(w * h)
            pos = 0
            for command in native[start + 4:]:
                pos += command >> 3
                if pos >= len(pixels):
                    break
                pixels[pos] = command & 7
                pos += 1
                if pos == len(pixels):
                    break
            ink = [i for i, value in enumerate(pixels) if value in (1, 2, 4)]
            if not ink or w > 16 or h > 16:
                continue
            slot = size * 96 + code - 32
            ax, ay = slot % 16 * 16, slot // 16 * 16
            advance = min(16, max(2, round(font.getlength(chr(code))/scale)+1))
            canvas = (advance*scale, 16*scale)
            face, outline = Image.new("L",canvas), Image.new("L",canvas)
            origin = (scale//2, baseline)
            ImageDraw.Draw(face).text(origin,chr(code),font=font,anchor="ls",fill=255)
            ImageDraw.Draw(outline).text(origin,chr(code),font=font,anchor="ls",fill=255,
                                         stroke_width=3,stroke_fill=255)
            atlas.paste(Image.merge("RGB",(face,outline,Image.new("L",canvas))),(ax*scale,ay*scale))
            # Anchor at the first regular face pixel for both faction palettes.
            anchor = next((i for i in ink if pixels[i] == 2), ink[0])
            records.append((len(ink), bytes((w,h,ax,ay,anchor%w,anchor//w,native[start+3],advance)) + pixels))
    output.mkdir(exist_ok=True, parents=True)
    (output/("dialog-font.bin" if dialog else "hud-font.bin")).write_bytes(b"W2FN0002"+struct.pack("<H",len(records))+b"".join(r for _,r in sorted(records,reverse=True)))
    if dialog:
        return atlas
    strips = bytearray()
    for faction in ("h", "o"):
        raw = (data / "Art" / (faction + "_top.bmp")).read_bytes()
        if struct.unpack_from("<HH", raw) != (448, 16) or len(raw) != 4 + 448 * 16:
            raise ValueError("Unexpected resource bar dimensions")
        strips.extend(raw[4:])
    (output / "hud-top.idx").write_bytes(strips)
    atlas.save(output/"hud-font.png")

if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("data",type=Path)
    parser.add_argument("output",type=Path)
    args=parser.parse_args()
    build(args.data,args.output)
