"""Add Combat's native graphics radio buttons to the stock game menu."""
import argparse
import hashlib
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile


def add_graphics_control(menu, preferences):
    if hashlib.sha256(menu).hexdigest() not in {
        'fba2defb6ce85473b3c4b87574827f423c581bf5e3fbfae39c1ff8a4ae551afc',
        '84e453cc8c24e665e0186f44d586be600c918d617a728d1e25007bbbe1ff38eb',
    }:
        raise ValueError('Unrecognized Combat Game Menu')
    stride = 86
    label_start = struct.unpack_from('<I', menu, 20)[0]
    controls = bytearray(menu[:label_start])
    labels = bytearray(menu[label_start:])
    for offset in range(0, len(controls), stride):
        label = struct.unpack_from('<I', controls, offset + 20)[0]
        struct.pack_into('<I', controls, offset + 20, label + 2 * stride)
    template = preferences[7 * stride:8 * stride]
    if struct.unpack_from('<HH', template, 32) != (1, 3):
        raise ValueError('Unrecognized Combat Preferences radio button')
    for control_id, left, right, text in ((7, 19, 110, b'c\x04C\x01lassic'), (8, 120, 239, b'r\x04R\x01emastered')):
        radio = bytearray(template)
        struct.pack_into('<I', controls, len(controls) - stride, len(controls))
        struct.pack_into('<I6H', radio, 0, 0, left, 215, right, 234, right-left+1, 20)
        struct.pack_into('<I', radio, 20, label_start + 2 * stride + len(labels))
        struct.pack_into('<H', radio, 32, control_id)
        controls.extend(radio)
        labels.extend(text + b'\0')
    return controls + labels


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('profile', 'stock_patch', 'output'):
        parser.add_argument(key, type=Path)
    parser.add_argument('--smpq', default='smpq')
    args = parser.parse_args()
    profile, stock, output = (p.resolve() for p in (args.profile, args.stock_patch, args.output))
    output.parent.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory() as directory:
        def mpq(*arguments):
            subprocess.run([args.smpq, *arguments], cwd=directory, check=True)
        menus = ('rez/gamemenu.bin', 'rez/bgamemnu.bin')
        mpq('-x', profile / 'War2Dat.mpq', *menus, 'rez/intrface.bin')
        preferences = Path(directory, 'rez/intrface.bin').read_bytes()
        for name in menus:
            menu = Path(directory, name)
            menu.write_bytes(add_graphics_control(menu.read_bytes(), preferences))
        archive = Path(directory, 'live.mpq')
        shutil.copyfile(stock, archive)
        mpq('-a', '-f', '-C', 'none', archive, *menus)
        shutil.copyfile(archive, output)


if __name__ == '__main__':
    main()
