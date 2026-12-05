"""Associate Combat world GRP resources with their native sprite packages."""
from pathlib import Path
import struct
import sys
import zlib

# Combat submits these faction sprites through its mobile pass. Other faction
# sprites are buildings and use a separate world pass.
BODIES = set("""battlshp catapult cleric destroy dknight dragon dwarves eyeofkil goblins
griffon grunt knight l_sub orn peon peong peonl skeleton spear sub tanker tankero
transp wizard x_sub zep""".split())
MOBILE_STOCK = {'death'}
WORKERS = ('peon', 'peong', 'peonl')
# These structures already have indexed atlas references in the seasonal catalogs.
STRUCTURES = set('''build_1 s_build1 mine s_mine l_mine x_mine patch l_patch x_patch
gate s_gate l_gate x_gate stone vcircle x_vcir dwall s_dwall l_dwall x_dwall
fbldwall ibldwall sbldwall fwalunit iwalunit swalunit'''.split())


def build(classic, output):
    assets = []
    for faction in ('human', 'orc', 'monster', 'other'):
        for sprite in sorted((classic / 'art/unit' / faction).glob('*.grp')):
            if sprite.stem == 'startloc' or (faction == 'other' and sprite.stem not in STRUCTURES | MOBILE_STOCK):
                continue
            name = sprite.relative_to(classic).as_posix().encode('ascii')
            role = WORKERS.index(sprite.stem) + 1 if faction == 'human' and sprite.stem in WORKERS else 0
            if faction != 'monster' and sprite.stem not in BODIES | MOBILE_STOCK:
                role = 4
            assets.append(struct.pack('<IBB', zlib.crc32(sprite.read_bytes()), role, len(name)) + name)
    with (output / 'native-bodies.bin').open('wb') as stream:
        stream.write(b'W2BODY02' + struct.pack('<H', len(assets)))
        stream.writelines(assets)


if __name__ == '__main__':
    # Older callers supplied an atlas directory between the two paths.
    paths = sys.argv[1:]
    if len(paths) not in (2, 3):
        sys.exit("usage: pack_direct.py CLASSIC [ATLAS] OUTPUT")
    build(Path(paths[0]), Path(paths[-1]))
