#!/bin/bash
# test-installer.sh: tries the installer on made-up cards. OFFICIAL: the unpacked official TWiLight Menu++; BUILT: the _nds folder that build.sh leaves in its new folder.
set -euo pipefail; cd "$(dirname "$0")/.."
exec "${PYTHON:-python3}" -B installer/test_kit.py "${OFFICIAL:?}" "${BUILT:?}"
