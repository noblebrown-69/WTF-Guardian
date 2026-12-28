#!/bin/sh
# Build a CurseForge-style zip: WTFGuardian-<version>.zip containing WTFGuardian/.
set -eu
cd "$(dirname "$0")/.."
version=$(sed -n 's/^## Version: //p' addon/WTFGuardian/WTFGuardian.toc | tr -d '\r')
out="dist-addon/WTFGuardian-${version}.zip"
mkdir -p dist-addon
rm -f "$out"
( cd addon && zip -qr "../$out" WTFGuardian )
echo "$out"
