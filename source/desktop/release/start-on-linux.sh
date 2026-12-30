#!/bin/sh
cd "$(dirname "$0")" || exit 1
if [ -f program/porchlight ]; then
    if [ -x program/porchlight ]; then exec program/porchlight; fi
    echo "Cannot run Setup. Extract the Linux archive again on a drive that allows programs to run." >&2
    exit 1
fi
if [ ! -f program/setup.py ]; then
    echo "Setup is missing. Extract the entire Linux or Python download and try again." >&2
    exit 1
fi
if python3 -c 'import sys; sys.exit(sys.version_info < (3, 9))' >/dev/null 2>&1; then exec python3 program/setup.py; fi
echo "Porchlight needs Python 3.9 or newer (the package python3)." >&2
exit 1
