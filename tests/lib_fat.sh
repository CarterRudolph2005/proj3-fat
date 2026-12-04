#!/bin/sh
# Shared helpers for test_part5.sh / test_part6.sh.
# Reads the FAT32 image directly with od/dd (independently of ./bin/filesys)
# so tests can check FAT entries, cluster chains and directory entries.
# Assumes a little-endian host (x86/ARM), as the project itself does.
# Callers set IMG, TMP, BIN and source this file after copying the image.

ok()  { pass=$((pass + 1)); echo "PASS  $1"; }
bad() {
	fail=$((fail + 1)); echo "FAIL  $1"
	[ -n "$2" ] && printf '%s\n' "$2" | sed 's/^/      /'
}
check() { [ "$2" = "$3" ] && ok "$1" || bad "$1" "want: [$3]  got: [$2]"; }

# run INPUT: feed INPUT to filesys on $IMG, kill after 10s; sets $out and $rc
run() {
	printf '%b' "$1" | "$BIN" "$IMG" > "$TMP/out" 2>&1 &
	pid=$!
	( sleep 10; kill "$pid" 2>/dev/null ) &
	timer=$!
	wait "$pid"; rc=$?
	kill "$timer" 2>/dev/null
	wait "$timer" 2>/dev/null
	out=$(cat "$TMP/out")
}

# output with prompts removed, empty lines dropped
body() {
	printf '%s\n' "$out" | sed 's#[^ ]*\.img[A-Z0-9/]*/> ##g' | grep -v '^$'
}

u8()  { od -An -tu1 -j "$1" -N1 "$IMG" | tr -d ' '; }
u16() { od -An -tu2 -j "$1" -N2 "$IMG" | tr -d ' '; }
u32() { od -An -tu4 -j "$1" -N4 "$IMG" | tr -d ' '; }

load_bpb() {
	BPS=$(u16 11); SPC=$(u8 13); RSV=$(u16 14); NF=$(u8 16)
	FATSZ=$(u32 36); ROOT=$(u32 44); FSI=$(u16 48)
	BPC=$((BPS * SPC)); EPC=$((BPC / 32))
}

EOC=268435448                       # 0x0FFFFFF8
# fat C [COPY]: low 28 bits of FAT entry C in FAT copy COPY (default 0)
fat() {
	v=$(u32 $(( (RSV + ${2:-0} * FATSZ) * BPS + 4 * $1 )))
	echo $((v & 268435455))
}
coff() { echo $(( (RSV + NF * FATSZ + ($1 - 2) * SPC) * BPS )); }
chain() {
	c=$1; acc=""
	while [ "$c" -ge 2 ] && [ "$c" -lt "$EOC" ]; do acc="$acc $c"; c=$(fat "$c"); done
	echo $acc
}
fsinfo_free() { u32 $((FSI * BPS + 488)); }
fats_equal() {
	a=$(dd if="$IMG" bs="$BPS" skip="$RSV" count="$FATSZ" 2>/dev/null | cksum)
	b=$(dd if="$IMG" bs="$BPS" skip=$((RSV + FATSZ)) count="$FATSZ" 2>/dev/null | cksum)
	[ "$a" = "$b" ]
}
# count of free clusters among clusters 2..N
free_count_upto() {
	n=0; c=2
	while [ "$c" -le "$1" ]; do [ "$(fat $c)" -eq 0 ] && n=$((n + 1)); c=$((c + 1)); done
	echo $n
}

# entry DIRCLUSTER NAME: prints "attr cluster size offset" of the live short
# entry NAME (uppercase, unpadded) or nothing if it is absent
entry() {
	want=$(printf '%-11s' "$2")
	for cl in $(chain "$1"); do
		base=$(coff "$cl"); i=0
		while [ "$i" -lt "$EPC" ]; do
			p=$((base + 32 * i)); i=$((i + 1))
			f=$(u8 "$p")
			[ "$f" -eq 0 ] && return
			[ "$f" -eq 229 ] && continue
			a=$(u8 $((p + 11)))
			[ "$a" -eq 15 ] && continue
			n=$(dd if="$IMG" bs=1 skip="$p" count=11 2>/dev/null)
			if [ "$n" = "$want" ]; then
				hi=$(u16 $((p + 20))); lo=$(u16 $((p + 26)))
				echo "$a $(( (hi << 16) | lo )) $(u32 $((p + 28))) $p"
				return
			fi
		done
	done
}
field() { echo "$1" | cut -d' ' -f"$2"; }

# 1 if no two consecutive clusters in "C1 C2 ..." are adjacent numbers
is_fragmented() {
	prev=""; for c in $1; do
		[ -n "$prev" ] && [ "$c" -ne $((prev + 1)) ] && { echo 1; return; }
		prev=$c
	done
	echo 0
}

# fsck_msdos (macOS) or fsck.fat (Linux) in no-change mode, if installed
fsck_check() {
	if command -v fsck_msdos > /dev/null 2>&1; then
		r=$(fsck_msdos -n "$IMG" 2>&1)
		case $r in *"Fix?"*|*rror*|*"Orphan"*" found"*) bad "$1" "$r" ;; *) ok "$1" ;; esac
	elif command -v fsck.fat > /dev/null 2>&1; then
		r=$(fsck.fat -n "$IMG" 2>&1) && ok "$1" || bad "$1" "$r"
	else
		echo "SKIP  $1 (no fsck_msdos / fsck.fat installed)"
	fi
}
