#!/bin/bash
set -euo pipefail
root="$(cd "$(dirname "$0")" && pwd)"
if ! /bin/bash "$root/preview/mac/Build.sh"; then
    echo "Preview build failed. The errors are shown above."
    read -r -p "Press Return to close…" reply
    exit 1
fi
open -n "$root/build/mac/Arctic UI Preview.app"
