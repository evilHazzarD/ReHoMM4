#!/usr/bin/env python3
"""Local ReHoMM4 save export/import, compatible with the browser .h4backup format.

Close the game and pause save synchronization first. Never overwrites existing saves.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import struct
import tempfile

MAGIC = "REHOMM4-SAVES-2"
MAX_FILES = 1000
MAX_BYTES = 128 * 1024 * 1024
MAX_HEADER = 1024 * 1024
NAME = re.compile(r"^[^.][^/\\\x00-\x1f\x7f:]*\.h4s$", re.IGNORECASE)
RESERVED = {"CON", "PRN", "AUX", "NUL", *(f"COM{i}" for i in range(1,10)), *(f"LPT{i}" for i in range(1,10))}


def valid_name(name):
    return (isinstance(name, str) and len(name.encode("utf-16-le")) // 2 <= 240
            and NAME.fullmatch(name) and not any(c in name for c in '<>"|?*')
            and name.split(".")[0].upper() not in RESERVED)


def kind(path):
    try:
        return path.lstat().st_mode
    except FileNotFoundError:
        return None


def directory(path, create=False):
    mode = kind(path)
    if mode is None:
        if not create:
            return None
        path.mkdir()
    elif not stat.S_ISDIR(mode):
        raise ValueError(f"Not a regular directory: {path}")
    return path


def save_dirs(player, create=False):
    if directory(player) is None:
        raise ValueError("Select an existing ReHoMM4 player directory.")
    install = player
    for part in ("data", "h4", "install"):
        install = directory(install / part, create)
        if install is None:
            return {"install":None, "games":None}
    games = [p for p in install.iterdir() if p.name.lower() == "games"]
    if len(games) > 1:
        raise ValueError("Ambiguous Games folder.")
    games = directory(games[0] if games else install / "games", create)
    return {"install":install, "games":games}


def snapshot_dirs(player, snapshot):
    if not re.fullmatch(r"snapshot-[0-9]+-[0-9.]+", snapshot):
        raise ValueError("Invalid snapshot name.")
    root = directory(player)
    root = directory(root / "save-backups") if root else None
    root = directory(root / snapshot) if root else None
    if root is None:
        raise ValueError("Snapshot not found.")
    return {loc:directory(root / loc) for loc in ("install", "games")}


def collect(dirs):
    entries, data = [], []
    total = 0
    for loc, folder in dirs.items():
        if folder is None:
            continue
        for path in sorted(folder.iterdir()):
            if path.suffix.lower() != ".h4s":
                continue
            if not valid_name(path.name):
                raise ValueError(f"Invalid portable save name: {path.name!r}")
            info = path.lstat()
            if not stat.S_ISREG(info.st_mode):
                raise ValueError("Save files must be regular files.")
            if len(entries) >= MAX_FILES or info.st_size > MAX_BYTES - total:
                raise ValueError("Backup exceeds size or file-count limits.")
            with path.open("rb") as f:
                contents = f.read(info.st_size + 1)
            after = path.lstat()
            if len(contents) != info.st_size or (after.st_ino,after.st_mtime_ns,after.st_size) != (info.st_ino,info.st_mtime_ns,info.st_size):
                raise ValueError("Save changed during export; close the game and pause save sync.")
            total += len(contents)
            entries.append({"location":loc,"name":path.name,"size":len(contents),"sha256":hashlib.sha256(contents).hexdigest()})
            data.append(contents)
    validate(entries)
    return entries, data


def validate(entries):
    if not isinstance(entries,list) or len(entries) > MAX_FILES:
        raise ValueError("Invalid save list.")
    total, names = 0, set()
    for e in entries:
        if (not isinstance(e,dict) or e.get("location") not in ("install","games") or not valid_name(e.get("name"))
                or type(e.get("size")) is not int or e["size"] < 0
                or not isinstance(e.get("sha256"),str) or not re.fullmatch("[0-9a-f]{64}",e["sha256"])):
            raise ValueError("Invalid save entry.")
        key = (e["location"],e["name"].lower())
        if key in names:
            raise ValueError("Duplicate save entry.")
        names.add(key)
        total += e["size"]
        if total > MAX_BYTES:
            raise ValueError("Backup exceeds 128 MB.")
    return total


def export_archive(dirs, archive):
    entries, data = collect(dirs)
    if not entries:
        raise ValueError("No saves to export.")
    header = json.dumps({"format":MAGIC,"files":entries},ensure_ascii=False,separators=(",",":")).encode()
    if len(header) > MAX_HEADER:
        raise ValueError("Backup header exceeds limit.")
    # Fully write a sibling temporary file and publish with an exclusive hard link.
    # No truncating an existing output or depending on POSIX rename-overwrite behavior.
    fd, temp = tempfile.mkstemp(prefix=".h4backup-",dir=archive.parent)
    try:
        with os.fdopen(fd,"wb") as out:
            out.write(struct.pack("<I",len(header)))
            out.write(header)
            for contents in data:
                out.write(contents)
            out.flush()
            os.fsync(out.fileno())
        os.link(temp,archive)
    finally:
        Path(temp).unlink(missing_ok=True)
    return len(entries)


def read_archive(path):
    with path.open("rb") as f:
        size = os.fstat(f.fileno()).st_size
        if size < 4 or size > MAX_BYTES + MAX_HEADER + 4:
            raise ValueError("Invalid backup size.")
        length = struct.unpack("<I",f.read(4))[0]
        if not 0 < length <= MAX_HEADER or length + 4 > size:
            raise ValueError("Invalid backup header.")
        header = json.loads(f.read(length).decode("utf-8"))
        if not isinstance(header,dict) or header.get("format") != MAGIC:
            raise ValueError("Not a ReHoMM4 save backup.")
        entries = header.get("files")
        if validate(entries) + length + 4 != size:
            raise ValueError("Invalid or incomplete backup.")
        data = []
        for e in entries:
            contents = f.read(e["size"])
            if len(contents) != e["size"] or hashlib.sha256(contents).hexdigest() != e["sha256"]:
                raise ValueError("Backup checksum mismatch.")
            data.append(contents)
        if f.read(1):
            raise ValueError("Backup changed during read.")
        return entries, data


def import_archive(player, archive):
    entries, data = read_archive(archive)  # all validation before touching save directories
    if not entries:
        return 0
    dirs = save_dirs(player, True)
    for loc, folder in dirs.items():
        names = {p.name.lower() for p in folder.iterdir()}
        if any(e["location"] == loc and e["name"].lower() in names for e in entries):
            raise ValueError("A save name already exists. Import refused; nothing replaced.")
    staged, published = [], []
    try:
        for e, contents in zip(entries,data):
            folder = dirs[e["location"]]
            fd, temp = tempfile.mkstemp(prefix=".h4restore-",dir=folder)
            temp = Path(temp)
            dest = folder / e["name"]
            staged.append(temp)
            with os.fdopen(fd,"wb") as out:
                out.write(contents)
                out.flush()
                os.fsync(out.fileno())
            os.link(temp,dest)
            published.append((temp,dest))
    except Exception:
        for temp,dest in reversed(published):
            # Remove only our new hard link, not another process's replacement.
            if dest.exists() and os.path.samefile(temp,dest):
                dest.unlink()
        raise
    finally:
        for temp in staged:
            temp.unlink(missing_ok=True)
    return len(entries)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--player-dir",required=True,type=Path,help="Explicit local ReHoMM4 player directory")
    parser.add_argument("--game-closed",required=True,action="store_true",help="Confirm game closed and save sync paused")
    sub = parser.add_subparsers(dest="action",required=True)
    export = sub.add_parser("export")
    export.add_argument("archive",type=Path)
    export.add_argument("--snapshot",help="Optional startup snapshot directory name")
    restore = sub.add_parser("import")
    restore.add_argument("archive",type=Path)
    args = parser.parse_args()
    try:
        if args.action == "export":
            dirs = snapshot_dirs(args.player_dir,args.snapshot) if args.snapshot else save_dirs(args.player_dir)
            count = export_archive(dirs,args.archive)
            print(f"Exported {count} save(s).")
        else:
            count = import_archive(args.player_dir,args.archive)
            print(f"Imported {count} save(s); existing saves not overwritten.")
    except (OSError,ValueError,TypeError) as error:
        parser.exit(1,f"Save operation refused: {error}\n")


if __name__ == "__main__":
    main()
