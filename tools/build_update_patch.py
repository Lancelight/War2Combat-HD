"""Stage a versioned NSIS update from a previous manifest and a full mod payload."""
import argparse
import hashlib
import shutil
from pathlib import Path


def read_manifest(path):
    return {name: digest for digest, name in (
        line.split("  ", 1) for line in path.read_text().splitlines()
    )}


def stage(previous, full, output):
    old = read_manifest(previous)
    new = read_manifest(full / "game-files.sha256")
    if old.keys() - new.keys():
        raise ValueError("This installer requires a full upgrade for file removals")
    output.mkdir(parents=True, exist_ok=False)
    changed = []
    for name, digest in new.items():
        if old.get(name) == digest:
            continue
        source = full / "Game" / name
        if hashlib.sha256(source.read_bytes()).hexdigest() != digest:
            raise ValueError(f"Payload mismatch for {name}")
        target = output / "Game" / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, target)
        changed.append(f"{digest}  {name}\n")
    if not changed:
        raise ValueError("The versions have identical game files")
    (output / "game-files.sha256").write_text("".join(changed))
    setup = output / "Setup"
    setup.mkdir()
    if old.get("War2Patch.mpq") != new.get("War2Patch.mpq"):
        shutil.copytree(full / "Setup", setup, dirs_exist_ok=True)
    (setup / "patch-base.sha256").write_text(old["ddraw.dll"] + "\n")
    shutil.copyfile(full / "install_remaster.ps1", output / "install_remaster.ps1")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("previous_manifest", "full_mod_folder", "patch_folder"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    stage(args.previous_manifest, args.full_mod_folder, args.patch_folder)
