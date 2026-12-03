#!/bin/sh
# getdata.sh -- copy DOOM 3's game data from your own copy of the game into base/ (make data).
#
#   GAMEDIR="/path/to/DOOM 3" tools/getdata.sh       (default: ~/Games/DOOM 3)
#
# GAMEDIR can be an installed game (base/pak000.pk4 ... pak008.pk4) or a folder with the
# three retail CD images (*.iso): pak000-pak004 are read straight out of the images
# (Setup/Data/base/) with 7z (on macOS without 7z the images are mounted with hdiutil).
#
# The GPL source is DOOM 3 1.3.1 and needs the 1.3.1 patch data (pak005-pak008: updated
# scripts and GUIs). If GAMEDIR doesn't have them, they are taken from the Mac 1.3.1 patch
# image (Doom3Mac1.3.1RevA.dmg) when it is in GAMEDIR (or PATCH_DMG=/path/to/it), else from
# id Software's official 1.3.1 Linux patch (doom3-linux-1.3.1.1304.x86.run, freely distributed
# by id), downloaded from a mirror of ftp.idsoftware.com. Both are checked against the known
# SHA-256 sums of the paks (the two patches carry identical pak005-008).
#
# Everything lands in base/, which is git-ignored: game data is NEVER committed.
set -eu

ROOT=$(cd "$(dirname "$0")/.." && pwd)
GAMEDIR=${GAMEDIR:-"$HOME/Games/DOOM 3"}
DEST=${DEST:-"$ROOT/base"}
PATCH_URL=${PATCH_URL:-"https://ftp.gwdg.de/pub/misc/ftp.idsoftware.com/idstuff/doom3/linux/doom3-linux-1.3.1.1304.x86.run"}
PATCH_SHA256=2f90dff20f2d3c0c47f17b3d6d45c4f0e7d27b986bf6084f21b85180cd1e03b4

sha256() {
	if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1; else shasum -a 256 "$1" | cut -d' ' -f1; fi
}

expected_sha() {	# the 1.3.1 patch paks
	case "$1" in
	pak005.pk4) echo d50a114eb655cb7f55da38870e1a992a9f4efe5c52910f83eba8fe6dbbe85657 ;;
	pak006.pk4) echo a0d28ebada2697f5a8d4d1f06a705d2335044bab9aee805679a2bd0c3b7d59b1 ;;
	pak007.pk4) echo e5d57ede9def75c7cbb0542ceef6ad56147c9a2162c8517f716410b9092965a0 ;;
	pak008.pk4) echo 57be0712bb180943ad51757b48486bc590e9242fd885704771c0a7102953d4b7 ;;
	esac
}

[ -d "$GAMEDIR" ] || { echo "no $GAMEDIR (set GAMEDIR=/path/to/DOOM 3)"; exit 1; }
mkdir -p "$DEST"

# 1. paks from an installed game (any case)
for p in "$GAMEDIR"/base/*.[pP][kK]4 "$GAMEDIR"/Setup/Data/base/*.[pP][kK]4; do
	[ -f "$p" ] || continue
	n=$(basename "$p" | tr 'A-Z' 'a-z')
	case "$n" in pak*.pk4) ;; *) continue ;; esac	# not game00.pk4 (Windows game DLL)
	[ -f "$DEST/$n" ] && [ "$(wc -c < "$p")" -eq "$(wc -c < "$DEST/$n")" ] && continue
	echo "copy $p -> base/$n"
	cp "$p" "$DEST/$n"; chmod 644 "$DEST/$n"
done

# 2. paks from the retail CD images
for iso in "$GAMEDIR"/*.[iI][sS][oO]; do
	[ -f "$iso" ] || continue
	echo "reading $iso"
	tmp=$(mktemp -d)
	if command -v 7z >/dev/null 2>&1; then
		7z x -y -o"$tmp" "$iso" 'Setup/Data/base/*.pk4' >/dev/null || true
	elif [ "$(uname -s)" = Darwin ]; then
		mnt="$tmp/mnt"; mkdir -p "$mnt" "$tmp/Setup/Data/base"
		hdiutil attach -readonly -nobrowse -mountpoint "$mnt" "$iso" >/dev/null
		cp "$mnt"/Setup/Data/base/*.pk4 "$tmp/Setup/Data/base/" 2>/dev/null || true
		hdiutil detach -quiet "$mnt"
	else
		echo "need 7z (p7zip-full / 7zip) to read $iso"; rm -rf "$tmp"; exit 1
	fi
	for p in "$tmp"/Setup/Data/base/*.pk4; do
		[ -f "$p" ] || continue
		n=$(basename "$p" | tr 'A-Z' 'a-z')
		case "$n" in pak*.pk4) ;; *) continue ;; esac
		echo "extract $(basename "$iso"):Setup/Data/base/$(basename "$p") -> base/$n"
		mv "$p" "$DEST/$n"; chmod 644 "$DEST/$n"
	done
	rm -rf "$tmp"
done

for n in pak000.pk4 pak001.pk4 pak002.pk4 pak003.pk4 pak004.pk4; do
	[ -f "$DEST/$n" ] || { echo "base/$n missing: GAMEDIR needs the installed game or the 3 CD images"; exit 1; }
done

# 3. the 1.3.1 patch paks
missing=""
for n in pak005.pk4 pak006.pk4 pak007.pk4 pak008.pk4; do
	if [ ! -f "$DEST/$n" ] || [ "$(sha256 "$DEST/$n")" != "$(expected_sha $n)" ]; then missing="$missing $n"; fi
done
# 3a. from id/Aspyr's Mac 1.3.1 patch image (Doom3Mac1.3.1RevA.dmg: an installer package whose
#     payload has base/pak005-008.pk4), in GAMEDIR or given as PATCH_DMG=/path/to/file.dmg
if [ -n "$missing" ]; then
	for dmg in ${PATCH_DMG:+"$PATCH_DMG"} "$GAMEDIR"/*.[dD][mM][gG]; do
		[ -f "$dmg" ] || continue
		command -v 7z >/dev/null 2>&1 || { echo "need 7z to read $dmg"; break; }
		echo "reading $dmg"
		tmp=$(mktemp -d)
		7z x -y -o"$tmp" "$dmg" '*/Archive.pax.gz' -r >/dev/null 2>&1 || true
		pax=$(find "$tmp" -name Archive.pax.gz | head -1)
		if [ -n "$pax" ]; then
			mkdir "$tmp/x"
			# the payload is an odc cpio archive (pax reads it too)
			( cd "$tmp/x" && gunzip -c "$pax" | cpio -i -d --quiet 2>/dev/null || gunzip -c "$pax" | pax -r ) || true
		fi
		still=""
		for n in $missing; do
			f="$tmp/x/base/$n"
			if [ -f "$f" ] && [ "$(sha256 "$f")" = "$(expected_sha $n)" ]; then
				echo "$(basename "$dmg") -> base/$n"
				mv "$f" "$DEST/$n"; chmod 644 "$DEST/$n"
			else
				still="$still $n"
			fi
		done
		rm -rf "$tmp"
		missing=$still
		[ -n "$missing" ] || break
	done
fi

# 3b. else download id's official Linux 1.3.1 patch
if [ -n "$missing" ]; then
	echo "1.3.1 patch data missing:$missing"
	echo "downloading id Software's official 1.3.1 patch: $PATCH_URL"
	tmp=$(mktemp -d)
	curl -fL --retry 3 -o "$tmp/patch.run" "$PATCH_URL"
	[ "$(sha256 "$tmp/patch.run")" = "$PATCH_SHA256" ] || { echo "checksum mismatch for the patch"; rm -rf "$tmp"; exit 1; }
	# a makeself archive: a shell header, then a gzipped tar
	skip=$(LC_ALL=C sed -n 's/^offset=`head -n \([0-9]*\) .*/\1/p' "$tmp/patch.run" | head -1)
	[ -n "$skip" ] || { echo "can't parse the makeself header"; rm -rf "$tmp"; exit 1; }
	mkdir "$tmp/x"
	tail -n +"$((skip + 1))" "$tmp/patch.run" | tar -xzf - -C "$tmp/x" base/pak005.pk4 base/pak006.pk4 base/pak007.pk4 base/pak008.pk4
	for n in $missing; do
		[ "$(sha256 "$tmp/x/base/$n")" = "$(expected_sha $n)" ] || { echo "checksum mismatch for $n"; rm -rf "$tmp"; exit 1; }
		echo "patch -> base/$n"
		mv "$tmp/x/base/$n" "$DEST/$n"; chmod 644 "$DEST/$n"
	done
	rm -rf "$tmp"
fi

# 4. the CD key, if your install has one (only needed for internet multiplayer)
for k in "$GAMEDIR/base/doomkey" "$GAMEDIR/doomkey"; do
	if [ -f "$k" ]; then cp "$k" "$DEST/doomkey"; echo "copy $k -> base/doomkey"; break; fi
done

echo "game data ready in base/ (git-ignored, never commit it)"
