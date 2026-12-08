#!/usr/bin/env python3
"""Witness receiver -- live log capture for the New 3DS ports.

Protocol: programme-support/witness-protocol.md (v1).

Run this on your PC BEFORE launching the game on the console:

    python witness-receiver.py

It binds UDP port 39731, prints every witness line live as it
arrives, and files lines per game/build tag into separate
timestamped captures in the folder this script lives in:

    witness-SAM-31-20261206-180501.log
    witness-JK-17-20261206-181133.log

One receiver serves every port's test builds (Serious Sam, Jedi
Knight, Jak) -- the tag at the start of each line decides the file.
Stop with Ctrl-C. No other setup: with the console's default
broadcast target it just works on the same Wi-Fi network. If your
router drops broadcast, put the PC's IP in the console's
witness.cfg instead (see the protocol doc).
"""

import argparse
import datetime
import os
import re
import socket
import sys

TAG_RE = re.compile(r"^([A-Za-z0-9]+)/([A-Za-z0-9.\-]+)\s")


def safe(name):
    return re.sub(r"[^A-Za-z0-9.\-]", "_", name)


def main():
    ap = argparse.ArgumentParser(description="Witness live-log receiver")
    ap.add_argument("--port", type=int, default=39731,
                    help="UDP port to bind (default 39731)")
    ap.add_argument("--bind", default="",
                    help="address to bind (default: all interfaces)")
    ap.add_argument("--outdir", default=None,
                    help="folder for capture files "
                         "(default: the folder this script lives in)")
    args = ap.parse_args()

    if args.outdir is None:
        args.outdir = os.path.dirname(os.path.abspath(__file__))
    os.makedirs(args.outdir, exist_ok=True)
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    try:
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    except OSError:
        pass
    sock.bind((args.bind, args.port))

    stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
    files = {}   # tag -> (fileobj, path)
    counts = {}  # tag -> line count

    print(f"[witness] listening on UDP {args.port} -- launch the game now.")
    print(f"[witness] captures go to {os.path.abspath(args.outdir)}")
    try:
        while True:
            data, addr = sock.recvfrom(65535)
            line = data.decode("utf-8", errors="replace").rstrip("\r\n")
            m = TAG_RE.match(line)
            tag = f"{m.group(1)}/{m.group(2)}" if m else "UNTAGGED"
            if tag not in files:
                name = (f"witness-{safe(m.group(1))}-{safe(m.group(2))}"
                        f"-{stamp}.log") if m else f"witness-untagged-{stamp}.log"
                path = os.path.join(args.outdir, name)
                files[tag] = (open(path, "a", encoding="utf-8"), path)
                counts[tag] = 0
                print(f"[witness] new tag {tag} -> {path}")
            fobj, _ = files[tag]
            fobj.write(line + "\n")
            fobj.flush()
            counts[tag] += 1
            print(line)
    except KeyboardInterrupt:
        print("\n[witness] stopped.")
    finally:
        for tag, (fobj, path) in files.items():
            fobj.close()
            print(f"[witness] {tag}: {counts[tag]} lines -> {path}")
        sock.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
