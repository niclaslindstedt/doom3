#!/bin/sh
# getdemo.sh -- install id Software's free DOOM 3 demo data into demo/ (make demo-data).
#
#   tools/getdemo.sh                              download the demo (485 MB) from a mirror of ftp.idsoftware.com
#   DEMO_FILE=/path/to/doom3-linux-1.1.1286-demo.x86.run tools/getdemo.sh     use a local copy
#
# The demo (version 1.1, November 2004) is id's Linux demo installer, a makeself archive; only
# demo/demo00.pk4 is taken from it. It is checked against known SHA-256 sums. The demo's
# license allows playing it but not redistributing it: demo/ is git-ignored, NEVER commit it.
set -eu

ROOT=$(cd "$(dirname "$0")/.." && pwd)
DEST=${DEST:-"$ROOT/demo"}
DEMO_URL=${DEMO_URL:-"https://ftp.gwdg.de/pub/misc/ftp.idsoftware.com/idstuff/doom3/linux/doom3-linux-1.1.1286-demo.x86.run"}
RUN_SHA256=b42260fd08feb13c2f035a3746f8c1e3472151f0f781b8a2d1da231dae818083
PAK_SHA256=16d7dfe6b9f7f0765b23169dfab79e927514457b069b9ece9583666f423ec6c1

sha256() {
	if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1; else shasum -a 256 "$1" | cut -d' ' -f1; fi
}

mkdir -p "$DEST"
if [ -f "$DEST/demo00.pk4" ] && [ "$(sha256 "$DEST/demo00.pk4")" = "$PAK_SHA256" ]; then
	echo "demo/demo00.pk4 is already installed"
	exit 0
fi

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
if [ -n "${DEMO_FILE:-}" ]; then
	run=$DEMO_FILE
else
	echo "downloading id Software's DOOM 3 demo: $DEMO_URL"
	curl -fL --retry 3 -o "$tmp/demo.run" "$DEMO_URL"
	run="$tmp/demo.run"
fi
[ "$(sha256 "$run")" = "$RUN_SHA256" ] || { echo "checksum mismatch for $run"; exit 1; }
skip=$(LC_ALL=C sed -n 's/^offset=`head -n \([0-9]*\) .*/\1/p' "$run" | head -1)
[ -n "$skip" ] || { echo "can't parse the makeself header"; exit 1; }
tail -n +"$((skip + 1))" "$run" | tar -xzf - -C "$tmp" demo/demo00.pk4
[ "$(sha256 "$tmp/demo/demo00.pk4")" = "$PAK_SHA256" ] || { echo "checksum mismatch for demo00.pk4"; exit 1; }
mv "$tmp/demo/demo00.pk4" "$DEST/demo00.pk4"
chmod 644 "$DEST/demo00.pk4"
echo "demo data ready in demo/ (git-ignored, never commit it); run with: make run-demo"
