#!/bin/sh
# Extra-credit black-box tests (dump, rm -r) on a temporary copy of the image.
# dump is compared byte-for-byte with the system's `hexdump -Cv` of the same
# file bytes (read straight from the image); rm -r is checked through freed
# FAT entries, the FSInfo free count and fsck (tests/lib_fat.sh).
# Cluster totals of the course image's trees (counted independently):
#   BLUE tree = 22 clusters (434, 437..457), RED tree = 113, GREEN tree = 13
# Usage (from repo root, after `make`): sh tests/test_extra.sh [clean_image]

BIN=./bin/filesys
CLEAN=${1:-../fat32_clean.img}
TMP=$(mktemp -d)
IMG="$TMP/fat32.img"
pass=0
fail=0
trap 'rm -rf "$TMP"' EXIT

[ -x "$BIN" ] || { echo "missing $BIN (run make)"; exit 2; }
[ -f "$CLEAN" ] || { echo "missing clean image: $CLEAN"; exit 2; }
. "$(dirname "$0")/lib_fat.sh"
fresh() { cp "$CLEAN" "$IMG" && chmod u+w "$IMG"; }
fresh
load_bpb

rep() { r=""; k=0; while [ "$k" -lt "$2" ]; do r="$r$1"; k=$((k + 1)); done; printf '%s' "$r"; }
has() { case $(body) in *"$1"*) return 0 ;; *) return 1 ;; esac; }
not_free() { n=0; for c in $1; do [ "$(fat "$c")" -ne 0 ] && n=$((n + 1)); done; echo $n; }
seq_list() { k=$1; while [ "$k" -le "$2" ]; do printf '%d ' "$k"; k=$((k + 1)); done; }
# file_bytes CHAIN N: first N bytes of a file, straight from the image
file_bytes() {
	for c in $1; do dd if="$IMG" bs="$BPC" skip=$(( $(coff "$c") / BPC )) count=1 2>/dev/null; done |
		head -c "$2"
}
# same_dump NAME DIRCLUSTER CMDS: run CMDS ending in `dump NAME`, compare to hexdump
same_dump() {
	e=$(entry "$2" "$1"); ch=$(chain "$(field "$e" 2)"); size=$(field "$e" 3)
	run "$3dump $1\nexit\n"
	file_bytes "$ch" "$size" | hexdump -Cv > "$TMP/want"
	body | grep -v '/> *$' | grep -v '^exit' > "$TMP/got"
	cmp -s "$TMP/want" "$TMP/got"
}

echo "--- dump"
if command -v hexdump > /dev/null 2>&1; then
	sum0=$(cksum < "$IMG")
	same_dump HELLO "$ROOT" "" && ok "dump HELLO matches hexdump -C (file not opened)" ||
		bad "dump HELLO" "$(diff "$TMP/want" "$TMP/got" | head -5)"
	same_dump LONGFILE "$ROOT" "" && ok "dump LONGFILE (430 clusters) matches hexdump -C" ||
		bad "dump LONGFILE" "$(diff "$TMP/want" "$TMP/got" | head -5)"
	check "dump leaves the image unchanged" "$(cksum < "$IMG")" "$sum0"
	run "creat FA\ncreat FB\nopen FA -w\nopen FB -w\nwrite FA \"$(rep 'A~' 300)\"
write FB \"$(rep B 512)\"\nwrite FA \"$(rep 'z.' 400)\"\nexit\n"
	check "FA is fragmented" "$(is_fragmented "$(chain "$(field "$(entry "$ROOT" FA)" 2)")")" 1
	same_dump FA "$ROOT" "" && ok "dump of a fragmented file matches hexdump -C" ||
		bad "dump FA" "$(diff "$TMP/want" "$TMP/got" | head -5)"
	same_dump CONGRATS 456 "$(printf 'cd BLUE\\n'; k=1; while [ $k -le 20 ]; do
		printf 'cd BLUE%d\\n' $k; k=$((k + 1)); done)" &&
		ok "dump in a subdirectory 21 levels deep" || bad "dump CONGRATS"
else
	echo "SKIP  dump/hexdump comparisons (hexdump not installed)"
fi
run 'cd GREEN\ndump F001\nexit\n'
check "dump of an empty file prints nothing" "$(body | grep -v '/> *$')" ""
run 'dump NOPE\ndump BLUE\ndump\nexit\n'
has "NOPE does not exist" && ok "dump nonexistent -> error" || bad "dump nonexistent" "$out"
has "BLUE is a directory" && ok "dump on a directory -> error" || bad "dump dir" "$out"
has "Usage: dump" && ok "dump without a name -> usage" || bad "dump usage" "$out"

echo "--- rm -r: errors"
fresh
free0=$(fsinfo_free)
run 'rm -r NOPE\nrm -r .\nrm -r ..\nrm -x BLUE\nexit\n'
has "NOPE does not exist" && ok "rm -r nonexistent -> error" || bad "rm -r nonexistent" "$out"
[ "$(body | grep -c 'cannot remove')" -eq 2 ] && ok "rm -r . and .. -> error" ||
	bad "rm -r dots" "$out"
has "Usage: rm" && ok "unknown rm flag -> usage" || bad "rm flag" "$out"
deep=$(printf 'cd BLUE\\n'; k=1; while [ $k -le 20 ]; do printf 'cd BLUE%d\\n' $k; k=$((k + 1)); done)
up=$(k=0; while [ $k -le 20 ]; do printf 'cd ..\\n'; k=$((k + 1)); done)
run "${deep}open CONGRATS -r\n${up}rm -r BLUE\nls\nexit\n"
has "CONGRATS is open" && ok "rm -r refuses a tree with an open file" || bad "open in tree" "$out"
check "...and frees nothing" "$(fsinfo_free)" "$free0"
check "...and keeps the whole tree" "$(not_free "434 $(seq_list 437 457)")" 22

echo "--- rm -r: whole trees"
fresh
free0=$(fsinfo_free)
off=$(field "$(entry "$ROOT" BLUE)" 4)
run 'rm -r BLUE\nls\nexit\n'
check "BLUE gone" "$(entry "$ROOT" BLUE)" ""
check "all 22 BLUE-tree clusters free (21 dirs + CONGRATS)" \
	"$(not_free "434 $(seq_list 437 457)")" 0
check "FSInfo free count +22" "$(fsinfo_free)" $((free0 + 22))
check "BLUE entry and long name -> 0xE5" "$(u8 "$off") $(u8 $((off - 32)))" "229 229"
case $(body | tr '\n' ' ') in
	"LONGFILE HELLO GREEN RED ") ok "root lists the rest" ;;
	*) bad "root after rm -r BLUE" "$out" ;;
esac
fsck_check "fsck clean after rm -r BLUE"
free1=$(fsinfo_free)
rc_=$(chain 436)
run 'rm -r RED\nrm -r GREEN\nexit\n'
check "RED and GREEN trees freed (113 + 13)" "$(fsinfo_free)" $((free1 + 126))
check "RED's fragmented chain free" "$(not_free "$rc_")" 0
check "only LONGFILE and HELLO left" "$(entry "$ROOT" RED)$(entry "$ROOT" GREEN)" ""
check "LONGFILE intact" "$(chain 3 | wc -w | tr -d " ")" 430
fats_equal && ok "both FAT copies identical" || bad "FAT copies differ"
fsck_check "fsck clean after rm -r RED / GREEN"
run 'mkdir AGAIN\nrm -r HELLO\nls\nexit\n'
check "freed cluster 434 reused by mkdir" "$(field "$(entry "$ROOT" AGAIN)" 2)" 434
check "rm -r on a plain file removes it" "$(entry "$ROOT" HELLO) $(fat 433)" " 0"

echo "--- rm -r: tree built with Part 3/5 commands"
fresh
free0=$(fsinfo_free)
run "mkdir T\ncd T\nmkdir SUB\n$(k=1; while [ $k -le 20 ]; do printf 'creat F%02d\\n' $k
	k=$((k + 1)); done)open F01 -w\nwrite F01 \"$(rep x 1200)\"\ncd SUB\ncreat DEEP
open DEEP -w\nwrite DEEP \"$(rep y 700)\"\nclose DEEP\ncd ..\nclose F01\ncd ..\nexit\n"
check "tree allocated 8 clusters (T x2, SUB, F01 x3, DEEP x2)" \
	"$(( free0 - $(fsinfo_free) ))" 8
run 'rm -r T\nexit\n'
check "rm -r returns every cluster" "$(fsinfo_free)" "$free0"
fsck_check "fsck clean after rm -r T"

echo "---- $pass passed, $fail failed"
[ "$fail" -eq 0 ]
