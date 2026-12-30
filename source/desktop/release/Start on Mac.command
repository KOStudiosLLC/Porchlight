#!/bin/sh
cd "$(dirname "$0")" || exit 1
if [ -x program/porchlight ] && [ "$(sysctl -n hw.optional.arm64 2>/dev/null)" = 1 ]; then program/porchlight; exit; fi   # built for Apple's own processors
if [ ! -f program/setup.py ]; then
    echo "Setup is missing. Extract the entire Mac or Python download and try again." >&2
    exit 1
fi
for p in python3 /opt/homebrew/bin/python3 /usr/local/bin/python3 /Library/Frameworks/Python.framework/Versions/Current/bin/python3; do
    if [ "$p" = python3 ] && [ "$(command -v python3)" = /usr/bin/python3 ] && ! xcode-select -p >/dev/null 2>&1; then continue; fi
    if "$p" -c 'import sys; sys.exit(sys.version_info < (3, 9))' >/dev/null 2>&1; then "$p" program/setup.py; exit; fi
done
echo "Porchlight needs Python 3.9 or newer. Get Python from python.org, then try again." >&2
exit 1
