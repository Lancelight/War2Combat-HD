"""Pack faction dialog artwork and indexed references for the live Combat controls."""
from pathlib import Path
import struct
from PIL import Image
from pack import Atlas
from pack_font import build


def pack_dialog(data, output):
    graphics = Atlas(data / "skins/Modern_Graphics.json")
    skin = Image.new("RGBA", (2048, 2048))
    for column, faction in enumerate(("Human", "Orc")):
        x = column * 1024
        skin.paste(graphics.canvas("pause_bg_" + faction.lower(), (1024, 1024), "RGBA"), (x, 0))
        widgets = Atlas(data / f"skins/Modern_Widgets_{faction}.json")
        for row, state in enumerate(("large", "large_hovered", "large_active")):
            skin.paste(widgets.canvas(state, (1024, 128), "RGBA"), (x, 1024 + 128 * row))
        # Combat's speed control uses the horizontal orientation of these widgets.
        for row, name in enumerate(("scroll_v", "scroll_slider", "scroll_up", "scroll_down",
                                    "scroll_up_active", "scroll_down_active")):
            sprite = widgets.crop(name, "RGBA")
            if name != "scroll_slider":
                sprite = sprite.transpose(Image.Transpose.ROTATE_90)
            sprite = sprite.resize((256, 64), Image.Resampling.LANCZOS)
            skin.paste(sprite, (1536 + column * 256, 1408 + row * 64))
    refs = bytearray()
    for size in ("128x144", "144x128", "144x64", "176x176", "192x128"):
        for faction in "ho":
            raw = (data / "Art" / (faction + size + ".bmp")).read_bytes()
            w, h = struct.unpack_from("<HH", raw)
            if len(raw) != 4 + w * h or w > 384 or h > 352:
                raise ValueError(size)
            refs.extend(raw[4:])
    (output / "dialog-panels.idx").write_bytes(refs)
    font = build(data, output, dialog=True)
    skin.paste(font.crop((0, 0, 1536, 576)), (0, 1408))
    hud = Atlas(data / "skins/Modern_HUD_Widgets.json")
    for slot, frame in enumerate((0, 1, 2, 4)):
        skin.paste(hud.crop(f"icons_{frame}", "RGBA"), (64 * slot, 1984))
    skin.save(output / "dialog-skin.png")


if __name__ == "__main__":
    import sys
    pack_dialog(*map(Path, sys.argv[1:]))
