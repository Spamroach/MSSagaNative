"""Import the two runtime files from a user-supplied US MS Saga ISO."""
import argparse
import hashlib
from pathlib import Path
import tempfile

FILES = {
    "SLUS_212.70": (2944224, "110f94dc75d454bc0ab2919547650191b62a2d0d6a4ea66cf091e6211260a942"),
    "AFSLIST0.AFS": (1606543360, "70cc06833a788b2ba83d6afdbc9f88fc5c70ce530303813de0fd8347a258e0ff"),
}
SECTOR = 2048


def extent(record):
    if len(record) < 34:
        raise ValueError("Truncated ISO directory record")
    return (int.from_bytes(record[2:6], "little") * SECTOR,
            int.from_bytes(record[10:14], "little"))


def locate(image):
    image.seek(16 * SECTOR)
    header = image.read(SECTOR)
    if header[:7] != b"\x01CD001\x01":
        raise ValueError("Expected a US PS2 ISO with 2048-byte sectors")
    offset, size = extent(header[156:])
    if not 0 < size <= 1024 * 1024:
        raise ValueError("Invalid root directory")
    image.seek(offset)
    root = image.read(size)
    entries = {}
    pos = 0
    while pos < len(root):
        length = root[pos]
        if not length:
            pos += SECTOR - pos % SECTOR
            continue
        record = root[pos:pos+length]
        pos += length
        start, count = extent(record)
        name = record[33:33+record[32]].split(b";")[0].decode("ascii")
        if name in FILES:
            if name in entries or count != FILES[name][0] or record[25] & 0x82:
                raise ValueError(f"Unexpected layout for {name}")
            entries[name] = start
    if entries.keys() != FILES.keys():
        raise ValueError("Expected MS Saga A New Dawn, US release SLUS-21270")
    return entries


def extract(iso, destination):
    if destination.exists() or destination.is_symlink():
        raise ValueError(f"Destination already exists. Choose a new folder with --out. {destination}")
    with iso.open("rb") as image:
        entries = locate(image)
        destination.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=destination.parent) as tmp:
            folder = Path(tmp) / "data"
            folder.mkdir()
            for name, (size, expected) in FILES.items():
                image.seek(entries[name])
                digest = hashlib.sha256()
                with (folder / name).open("xb") as output:
                    while size:
                        chunk = image.read(min(size, 4 * 1024 * 1024))
                        if not chunk:
                            raise ValueError(f"Truncated ISO while reading {name}")
                        output.write(chunk)
                        digest.update(chunk)
                        size -= len(chunk)
                if digest.hexdigest() != expected:
                    raise ValueError(f"Unrecognized {name}. Check your original US disc dump.")
                print(f"Verified {name}")
            folder.rename(destination)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("iso", type=Path)
    parser.add_argument("--out", type=Path, default=Path(__file__).resolve().parent / "disc_extracted")
    args = parser.parse_args()
    try:
        extract(args.iso, args.out)
    except (OSError, ValueError) as error:
        parser.exit(1, f"Import failed. {error}\n")
    print(f"Select this folder in the launcher if needed. {args.out.resolve()}")
