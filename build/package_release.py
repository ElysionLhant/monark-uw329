import hashlib
import json
import zipfile
from datetime import datetime, timezone
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT.parent / "Monark-UW329-v1.1.0.zip"
MANIFEST = ROOT / "release-manifest.json"


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest().upper()


def included(path):
    relative = path.relative_to(ROOT)
    if relative.parts[0] in (".git", "output", "__pycache__", "backup"):
        return False
    if path.name == MANIFEST.name or path.suffix in (".log", ".dmp", ".zip", ".obj", ".pdb", ".ilk", ".exp", ".lib"):
        return False
    return path.is_file()


def main():
    if OUT.exists():
        raise SystemExit(f"Refusing to overwrite: {OUT}")
    files = [p for p in sorted(ROOT.rglob("*")) if included(p)]
    records = [{"path": p.relative_to(ROOT).as_posix(), "bytes": p.stat().st_size, "sha256": sha256(p)} for p in files]
    manifest = {
        "created_utc": datetime.now(timezone.utc).isoformat(),
        "package": "Monark-UW329 v1.1.0",
        "author": "ElysionLhant",
        "file_count": len(records),
        "total_bytes": sum(record["bytes"] for record in records),
        "contains_game_executable": False,
        "contains_save_data_or_dump": False,
        "files": records,
    }
    MANIFEST.write_text(json.dumps(manifest, indent=2, ensure_ascii=False), encoding="utf-8")
    files.append(MANIFEST)
    with zipfile.ZipFile(OUT, "x", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as archive:
        for path in files:
            archive.write(path, arcname=f"Monark-UW329/{path.relative_to(ROOT).as_posix()}")
    with zipfile.ZipFile(OUT, "r") as archive:
        bad = archive.testzip()
        if bad is not None:
            raise SystemExit(f"ZIP CRC failed: {bad}")
        entries = len(archive.infolist())
    result = {"zip": str(OUT), "bytes": OUT.stat().st_size, "entries": entries, "sha256": sha256(OUT), "crc_verified": True}
    (ROOT.parent / "Monark-UW329-v1.1.0.zip.sha256").write_text(f"{result['sha256']}  {OUT.name}\n", encoding="utf-8")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
