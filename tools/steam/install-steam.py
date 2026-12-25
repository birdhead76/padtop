#!/usr/bin/python3 -I
"""Install Valve's native arm64 Steam client into a folder (default /data/steam).

Every package comes from Valve's update server and is checked against the
sha256 in Valve's own manifest before it is unpacked. Run as the normal user.
"""
import hashlib, os, re, sys, urllib.request, zipfile

BASE = "https://client-update.steamstatic.com/"
DEST = os.path.realpath(sys.argv[1] if len(sys.argv) > 1 else "/data/steam")
HOME = os.path.expanduser("~")


def fetch(name):
    with urllib.request.urlopen(BASE + name, timeout=60) as r:
        return r.read()


def link(target, path):
    if os.path.islink(path):
        if os.readlink(path) == target:
            return
        sys.exit(f"{path} already points somewhere else")
    if os.path.exists(path):
        sys.exit(f"{path} already exists")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    os.symlink(target, path)


text = fetch("steam_client_linuxarm64").decode()
packages = []
for name, body in re.findall(r'"([\w.-]+)"\s*\{([^{}]*)\}', text):
    d = dict(re.findall(r'"(\w+)"\s+"([^"]*)"', body))
    if "file" in d:
        packages.append((name, d["file"], int(d["size"]), d["sha2"]))
if len(packages) < 15:
    sys.exit("the manifest does not look right")

cache = os.path.join(DEST, "package")
os.makedirs(cache, exist_ok=True)
paths = []
for name, fn, size, sha in packages:
    if "/" in fn:
        sys.exit(f"bad file name {fn}")
    p = os.path.join(cache, fn)
    if not (os.path.exists(p) and os.path.getsize(p) == size):
        data = fetch(fn)
        with open(p, "wb") as f:
            f.write(data)
    with open(p, "rb") as f:
        if hashlib.file_digest(f, "sha256").hexdigest() != sha:
            os.remove(p)
            sys.exit(f"{name}: sha256 mismatch, stopped")
    paths.append(p)
print(len(paths), "packages verified")

for p in paths:
    with zipfile.ZipFile(p) as z:
        for i in z.infolist():
            fn = i.filename.replace("\\", "/")
            out = os.path.normpath(os.path.join(DEST, fn))
            if not out.startswith(DEST + "/"):
                sys.exit(f"bad path in {p}: {fn}")
            mode = i.external_attr >> 16
            if fn.endswith("/"):
                os.makedirs(out, exist_ok=True)
                continue
            os.makedirs(os.path.dirname(out), exist_ok=True)
            if os.path.lexists(out):
                os.remove(out)
            if (mode & 0o170000) == 0o120000:
                os.symlink(z.read(i).decode(), out)
                continue
            with z.open(i) as src, open(out, "wb") as dst:
                while b := src.read(1 << 20):
                    dst.write(b)
            with open(out, "rb") as f:
                head = f.read(4)
            run = head == b"\x7fELF" or head[:2] == b"#!"
            os.chmod(out, 0o755 if run else (mode & 0o755) or 0o644)

link(DEST, HOME + "/.local/share/Steam")
for name, sub in (("steam", ""), ("root", ""), ("sdkarm64", "/linuxarm64"),
                  ("sdk64", "/linux64"), ("sdk32", "/linux32")):
    link(DEST + sub, HOME + "/.steam/" + name)
games = os.path.join(DEST, "game")
os.makedirs(games, exist_ok=True)
if not os.path.lexists(os.path.join(DEST, "steamapps")):
    os.symlink("game", os.path.join(DEST, "steamapps"))
print("unpacked into", DEST)
