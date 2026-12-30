#!/usr/bin/env python3
"""Read-only pin check. Never installs or changes an SDK."""
import hashlib
import json
from pathlib import Path
import sys


def tree_hash(root):
    digest = hashlib.sha256()
    for folder in ("include", "lib", "share"):
        for path in sorted((root / folder).rglob("*")):
            if path.is_file():
                digest.update(path.relative_to(root).as_posix().encode() + b"\0")
                digest.update(hashlib.sha256(path.read_bytes()).digest())
    return digest.hexdigest()


def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: wlan_diag_sdk.py ISOLATED_CALICO_ROOT")
    root = Path(sys.argv[1]).resolve()
    if root == Path("/opt/devkitpro/calico"):
        raise SystemExit("the SDK must be an isolated pinned copy, not /opt")
    repo = Path(__file__).resolve().parents[2]
    pin = json.loads((repo / "universal/wlan_diag/sdk-inputs.json").read_text())
    if tree_hash(root) != pin["calico_tree_sha256"]:
        raise SystemExit("isolated Calico include/lib/share pin mismatch")
    compiler = Path("/opt/devkitpro/devkitARM/bin/arm-none-eabi-gcc")
    if hashlib.sha256(compiler.read_bytes()).hexdigest() != pin["gcc_sha256"]:
        raise SystemExit("devkitARM compiler pin mismatch")
    backend = Path("/opt/devkitpro/devkitARM/libexec/gcc/arm-none-eabi/16.1.0/cc1")
    if hashlib.sha256(backend.read_bytes()).hexdigest() != pin["cc1_sha256"]:
        raise SystemExit("devkitARM C compiler backend pin mismatch")
    print("Pinned isolated Calico headers/libraries/specs and compiler: PASS")


if __name__ == "__main__":
    main()
