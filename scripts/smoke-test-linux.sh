#!/usr/bin/env bash
# Start the bundle on a clean system, to catch libraries missing from it.
# Run as root in a container without Qt, with the bundle's parent at /dist:
#   podman run --rm -v "$PWD/dist":/dist:ro -v "$PWD/scripts":/scripts:ro \
#       ubuntu:26.04 bash /scripts/smoke-test-linux.sh
set -euo pipefail

export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
# Only what a desktop system already has: graphics and X11 libraries.
apt-get install -y -qq --no-install-recommends \
    xvfb fonts-dejavu-core libgl1 libegl1 libopengl0 libgbm1 \
    libxkbcommon-x11-0 libxcomposite1 libxcursor1 libxdamage1 libxi6 \
    libxkbfile1 libxrandr2 libxtst6 libwayland-client0 libwayland-cursor0 \
    libwayland-egl1 >/dev/null

bundle=/dist/TinyTools
for elf in bin/TinyTools libexec/QtWebEngineProcess plugins/platforms/libqxcb.so; do
    if LD_LIBRARY_PATH="$bundle/lib" ldd "$bundle/$elf" | grep "not found"; then
        echo "error: $elf needs libraries that are not in the bundle" >&2
        exit 1
    fi
done

# One site, so that the browser engine starts too.
data="$HOME/.local/share/TinyTools"
mkdir -p "$data"
echo '{"resources":[{"id":"a","name":"A","url":"https://example.com/","enabled":true}]}' \
    > "$data/settings.json"

Xvfb :9 -screen 0 1280x800x24 >/dev/null 2>&1 &
sleep 1
status=0
DISPLAY=:9 TINYTOOLS_NO_SANDBOX=1 timeout 15 "$bundle/bin/tinytools" || status=$?
# 124: still running when the time was up.
if [[ $status -ne 124 ]]; then
    echo "error: TinyTools exited with status $status" >&2
    exit 1
fi
if ! grep "Application initialized, 1 resources" "$data/tinytools.log"; then
    echo "error: TinyTools did not finish starting" >&2
    exit 1
fi
echo "==> Bundle starts on a clean system"
