#!/bin/bash
set -euo pipefail
project_dir="$(cd "$(dirname "$0")" && pwd)"
if ! /bin/bash "$project_dir/preview/mac/Build.sh"; then
    echo "Preview build failed. See the errors above."
    read -r -p "Press Return to close…" reply
    exit 1
fi
/usr/bin/open -n "$project_dir/build/mac/Arctic UI Preview.app"
