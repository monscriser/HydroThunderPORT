#!/usr/bin/env bash
# sync_lab.sh: takes the renderer and the app from this repository to the build folder. Only what changed gets a new date.
set -euo pipefail
repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd); lab=${HTH_LAB:-$HOME/hth-lab}
rsync -rc --delete "$repo/native/nxr/" "$lab/nxr/"
rsync -rc --delete "$repo/app/" "$lab/app/"
