#!/usr/bin/env python3
"""Writes update.json (the game, public) and server.json (the board, private): version, checksums and the
newest part of CHANGELOG.md.   update_info.py <folder>   or   update_info.py --notes"""
import hashlib, json, pathlib, re, sys
root = pathlib.Path(__file__).resolve().parent.parent
version = (root / "VERSION").read_text().split()[0]
assert re.fullmatch(r"\d{1,4}\.\d{1,4}\.\d{1,4}", version), "VERSION needs three numbers with dots"
part = re.search(rf"^## {re.escape(version)}\s*\n(.*?)(?=^## |\Z)", (root / "CHANGELOG.md").read_text(), re.M | re.S)
assert part, f"CHANGELOG.md has no part for {version}"
if sys.argv[1] == "--notes":
    print(part[1].strip())
    sys.exit()
d = pathlib.Path(sys.argv[1])
for out, name in (("update.json", "ARKIZA-Flight-Sim-Setup.exe"), ("server.json", "arkiza-server-install.run")):
    f = d / name
    if f.exists():
        info = {"size": f.stat().st_size, "sha256": hashlib.sha256(f.read_bytes()).hexdigest()}
        (d / out).write_text(json.dumps({"version": version, "notes": re.findall(r"^- (.+)$", part[1], re.M), "files": {name: info}}, indent=1) + "\n")
