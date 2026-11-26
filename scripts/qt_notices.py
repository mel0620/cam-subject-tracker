"""Collect license texts and attribution manifests from checksum-locked Qt sources."""
import hashlib
import sys
import tarfile
import urllib.request
from pathlib import Path, PurePosixPath

MODULES = {
    "qtbase": "df2f4a230be4ea04f9798f2c19ab1413a3b8ec6a80bef359f50284235307b546",
    "qtdeclarative": "404dd6d2d206bb882ecd6622f0c708c9d6bd724a4d83776e13c49761c159d215",
    "qtsvg": "fc41c47b69ca1f80473cd4b11996394155781105345392961d064d04f95d5bef",
}
cache = Path(".build-tools/qt-sources")
cache.mkdir(parents=True, exist_ok=True)
output = Path(sys.argv[1])
output.mkdir(parents=True, exist_ok=True)
for module, expected in MODULES.items():
    archive = cache / f"{module}-everywhere-src-6.5.3.tar.xz"
    url = f"https://download.qt.io/archive/qt/6.5/6.5.3/submodules/{archive.name}"
    if not archive.exists():
        temporary = archive.with_suffix(".part")
        urllib.request.urlretrieve(url, temporary)
        temporary.replace(archive)
    with archive.open("rb") as file:
        if hashlib.file_digest(file, "sha256").hexdigest() != expected:
            raise ValueError(f"Unexpected SHA-256 for {archive}")
    with tarfile.open(archive, "r|xz") as sources, (output / f"{module}.txt").open("w", encoding="utf-8") as notice:
        notice.write(f"Qt 6.5.3 / {module}\nCorresponding source: {url}\nSHA-256: {expected}\n")
        for member in sources:
            path = PurePosixPath(member.name)
            name = path.name.lower()
            if not member.isfile():
                continue
            if ("LICENSES" in path.parts or name.startswith(("license", "licence", "copying", "copyright", "notice"))
                    or name == "qt_attribution.json") and member.size < 1_000_000:
                content = sources.extractfile(member).read()
                if b"\x00" not in content:
                    notice.write(f"\n\n--- {path} ---\n{content.decode('utf-8', 'replace')}\n")
