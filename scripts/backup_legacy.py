"""Local, read-only backup of legacy Twitch installation and app data."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import stat
import zipfile

OLD = "VTWI00001"
CHUNK = 1024 * 1024

def digest_stream(stream):
    h = hashlib.sha256()
    for block in iter(lambda: stream.read(CHUNK), b""):
        h.update(block)
    return h.hexdigest()

def collect(root):
    required = root / "app" / OLD
    if not required.is_dir():
        raise ValueError("Missing app/VTWI00001; check VitaShell access and ux0 layout")
    candidates = [required, root / "data" / "VitaTwitch"]
    users = root / "user"
    if users.is_dir():
        for user in sorted(users.iterdir()):
            if user.is_symlink():
                raise ValueError("Unexpected symbolic link in user directory")
            if user.is_dir():
                candidates.append(user / "savedata" / OLD)
    present, missing = [], []
    for path in candidates:
        for parent in (path, *path.parents):
            if parent == root:
                break
            if parent.is_symlink():
                raise ValueError("Unexpected symbolic link in backup source")
        if path.is_dir():
            present.append(path)
        elif path.exists():
            raise ValueError("Expected a directory")
        else:
            missing.append(path.relative_to(root).as_posix())
    return present, missing

def fail_walk(error):
    raise error

def backup(root, dest):
    root = root.resolve(strict=True)
    dest = dest.resolve()
    if not root.is_dir() or dest == root or root in dest.parents:
        raise ValueError("Destination must be outside the source ux0 root")
    sources, missing = collect(root)
    manifest = {}
    # Exclusive creation; never overwrite an earlier backup.
    fd = os.open(dest, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    try:
        with os.fdopen(fd, "wb") as out:
            with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, allowZip64=True) as z:
                for source in sources:
                    for directory, subdirs, names in os.walk(source, followlinks=False, onerror=fail_walk):
                        subdirs.sort()
                        names.sort()
                        base = Path(directory)
                        if any((base / d).is_symlink() for d in subdirs):
                            raise ValueError("Unexpected symbolic link in backup source")
                        z.write(base, base.relative_to(root).as_posix() + "/")
                        for name in names:
                            path = base / name
                            if path.is_symlink() or not stat.S_ISREG(path.stat().st_mode):
                                raise ValueError("Unexpected non-regular file")
                            relative = path.relative_to(root).as_posix()
                            h = hashlib.sha256()
                            with path.open("rb") as src, z.open(relative, "w", force_zip64=True) as dst:
                                for block in iter(lambda: src.read(CHUNK), b""):
                                    h.update(block)
                                    dst.write(block)
                            manifest[relative] = h.hexdigest()
                z.writestr("BACKUP-MANIFEST.json", json.dumps({"sha256": manifest, "missing_optional_paths": missing}, indent=2))
            out.flush()
            os.fsync(out.fileno())
        with zipfile.ZipFile(dest) as z:
            if z.testzip() is not None:
                raise IOError("ZIP integrity check failed")
            for name, expected in manifest.items():
                with z.open(name) as src:
                    if digest_stream(src) != expected:
                        raise IOError("Archived file hash mismatch")
        print(f"Verified {len(manifest)} files. Original installation and data were not changed.")
        if missing:
            print("Missing optional directories (check source layout):", ", ".join(missing))
        return len(manifest)
    except BaseException:
        # Remove only the incomplete archive created by this invocation.
        dest.unlink(missing_ok=True)
        raise

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ux0", type=Path)
    parser.add_argument("archive", type=Path)
    parser.add_argument("--private-destination", action="store_true", help="Confirm the destination is private/encrypted; ZIP itself is not encrypted")
    args = parser.parse_args()
    if not args.private_destination:
        parser.error("Use an encrypted local destination; archive contains private credentials.")
    backup(args.ux0, args.archive)

if __name__ == "__main__":
    main()
