#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# Put the page together in build/web. Without an image it can only put the original firmware back.
# With an image (bt425-kiss.bin) it offers it, 1.5 or later: earlier ones lose the original firmware. Only for private use while Telink's licence is unclear: see README.md.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); out=$here/../build/web
(($# <= 1)) || { echo "One image: the latest"; exit 1; }
rm -rf "$out"; mkdir -p "$out"
cp -r "$here"/{index.html,style.css,js,vendor,licences} "$out/"
if (($#)); then
    mkdir "$out/firmware"
    python3 -I - "$out/firmware" "$@" <<'P'
import hashlib, json, re, shutil, sys
out, releases = sys.argv[1], []
for path in sys.argv[2:]:
    d = open(path, "rb").read(); v = re.search(rb"K1 KISS ([\d.]+)", d[: int.from_bytes(d[24:28], "little")]).group(1).decode()
    if tuple(map(int, v.split("."))) < (1, 5): sys.exit(f"{v} would lose the original firmware")
    name = f"bt425-kiss-{v}.bin"; shutil.copyfile(path, f"{out}/{name}")
    releases.append({"version": v, "file": name, "sha256": hashlib.sha256(d).hexdigest()})
json.dump({"releases": releases}, open(f"{out}/releases.json", "w"), indent=1)
print("Firmware:", ", ".join(r["version"] for r in releases))
P
fi
echo "Try it: python3 -m http.server -b 127.0.0.1 -d build/web 8000, then http://localhost:8000 in Chrome"
