#!/usr/bin/env bash
# Sync slagverk to the norns and build the UGens there.
#   tools/deploy.sh            sync + build (plugin and test tools)
#   tools/deploy.sh --install  also copy the plugin into SuperCollider's user Extensions and restart the norns
#                              software (needed after any change to ugens/src, ugens/dsp, ugens/rack or the classes).
# A restart does not bring back the running script: reload it afterwards (e.g. lagom).
set -euo pipefail
HOST="${NORNS_SSH:-we@norns.tretiotre.local}"
DIR="$(cd "$(dirname "$0")/.." && pwd)"
rsync -a --delete --exclude .git --exclude tools/bin --exclude "ugens/bin/*" "$DIR/" "$HOST:/home/we/dust/code/slagverk/"
ssh "$HOST" 'cd ~/dust/code/slagverk && sh ugens/build.sh'
# The built plugin is committed (ugens/bin/SlagverkUGens.so): norns users install from git and can't build.
mkdir -p "$DIR/ugens/bin" && scp -q "$HOST:/home/we/dust/code/slagverk/ugens/bin/SlagverkUGens.so" "$DIR/ugens/bin/"
if [ "${1:-}" = "--install" ]; then
  ssh "$HOST" 'mkdir -p ~/.local/share/SuperCollider/Extensions/slagverk &&
    cp ~/dust/code/slagverk/ugens/bin/SlagverkUGens.so ~/.local/share/SuperCollider/Extensions/slagverk/ &&
    sudo systemctl stop "norns-*"; sudo systemctl start norns.target'
  echo "installed; norns restarting (~25 s). Reload the script you were running."
fi
