# How to rebuild the Mermaid payloads (three JS files in this directory, all
# taken from mermaidx-0.9.5).
#
# They are in the repository because they are plain JS and the same on every
# platform. qjsc compiles them to bytecode at build time (see
# src/mdhtml/CMakeLists.txt), so nothing has to be shipped beside the program
# and no platform needs node. They cannot be read or reviewed, though, so this
# recipe comes with them.
#
#   mermaid.js     official bundle (contains mermaid 11.16.0)  3565102 bytes
#   dom_shim.js    fake DOM/SVG environment                      53972 bytes
#   path_bbox.js   mermaidx's PATH_BBOX_JS constant               4823 bytes
#
# Why not import mermaidx: it pulls in optional dependencies such as termaid,
# too much for one string. PATH_BBOX_JS is just an r"""...""" constant in
# path_bbox.py.
#
# Usage, when upgrading mermaidx:
#   python extract_mermaid_payload.py <mermaidx dir>          # regenerate
#   python extract_mermaid_payload.py <mermaidx dir> --check  # hashes only
#
# The Mermaid version is the version:"11.x.y" in the bundle, not mermaidx's own
# version; the two are upgraded independently.
#
# Line endings: these three files are CRLF in mermaidx (so are its .py files)
# and are copied unchanged, which is why .gitattributes marks them -text.
# Without that git would store LF and check out different bytes per platform,
# and the hashes below would not match. Always read files as bytes (read_bytes,
# or read_bytes().decode()), never with read_text(), whose universal newlines
# silently turn CRLF into LF.

import hashlib
import pathlib
import re
import sys

# path_bbox.js is LF (4690 bytes), like the JS literal it comes from. The copy
# in the upstream example is CRLF with 4823 bytes because write_text() on
# Windows turned its line endings into \r\n. The literal is what counts; do not
# copy the example's size.
EXPECTED = {
    "mermaid.js": "1dd12fadbfa258c3ac600e9e7f1d6a3d",
    "dom_shim.js": "d8d380c55772e2868cdd075d4c42a5c5",
    "path_bbox.js": "8f82e27f69973c1e31fd488dfa67435e",
}

HERE = pathlib.Path(__file__).resolve().parent


def md5(data: bytes) -> str:
    return hashlib.md5(data).hexdigest()


def build(mermaidx: pathlib.Path) -> dict[str, bytes]:
    assets = mermaidx / "mermaidx" / "assets"
    payload = {
        "mermaid.js": (assets / "mermaid.js").read_bytes(),
        "dom_shim.js": (assets / "dom_shim.js").read_bytes(),
    }
    # read_bytes + decode keeps CRLF (read_text would turn it into LF).
    py = (mermaidx / "mermaidx" / "path_bbox.py").read_bytes().decode("utf-8")
    match = re.search(r'PATH_BBOX_JS\s*=\s*r?"""(.*?)"""', py, re.S)
    if match is None:
        raise SystemExit("PATH_BBOX_JS not found in path_bbox.py; upstream may have changed")
    payload["path_bbox.js"] = match.group(1).encode("utf-8")
    return payload


def main() -> int:
    if len(sys.argv) < 2:
        print(__doc__ or "Usage: see the comment at the top of this file")
        return 2
    check_only = "--check" in sys.argv
    mermaidx = pathlib.Path(sys.argv[1]).resolve()
    if not mermaidx.is_dir():
        raise SystemExit(f"Not a directory: {mermaidx}")

    payload = build(mermaidx)
    bad = 0
    for name, data in payload.items():
        digest = md5(data)
        expected = EXPECTED.get(name)
        state = "OK" if digest == expected else "CHANGED"
        print(f"{name:16} {len(data):>9} bytes  md5={digest}  [{state}]")
        if digest != expected:
            bad += 1
            if check_only:
                continue
        if not check_only:
            (HERE / name).write_bytes(data)
    if bad and check_only:
        print("Hashes differ from the repository: rerun without --check if you mean to upgrade")
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
