#!/bin/sh
# Part 6 black-box tests (rm, rmdir): runs ./bin/filesys on a temporary copy
# of the course image, then checks the image itself with od/dd
# (tests/lib_fat.sh): freed FAT entries, deletion markers, FSInfo, fsck.
# Known layout of the course fat32.img (512-byte clusters):
#   root: LONGFILE(3, 430 clusters) HELLO(433) BLUE(434) GREEN(435) RED(436)
#   BLUE -> BLUE1(437) -> BLUE2(438); RED holds empty dirs RED001(470)..RED100
#   GREEN holds empty files F001..F100 (no clusters); first free cluster = 582
# Usage (from repo root, after `make`): sh tests/test_part6.sh [clean_image]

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
# all_free "C1 C2 ...": prints how many of the clusters are NOT free
not_free() { n=0; for c in $1; do [ "$(fat "$c")" -ne 0 ] && n=$((n + 1)); done; echo $n; }
words() { echo $1 | wc -w | tr -d ' '; }
# names N PREFIX: PREFIX01 .. PREFIXN, newline-separated commands with CMD
cmds() { k=1; while [ "$k" -le "$3" ]; do printf '%s %s%02d\\n' "$1" "$2" "$k"; k=$((k + 1)); done; }

echo "--- rm: errors"
run 'rm NOPE\nrm BLUE\nrm\nexit\n'
has "NOPE does not exist" && ok "rm nonexistent -> error" || bad "rm nonexistent" "$out"
has "is a directory" && ok "rm on a directory -> error" || bad "rm dir" "$out"
has "Usage: rm" && ok "rm without a name -> usage" || bad "rm usage" "$out"
run 'open HELLO -r\nrm HELLO\nexit\n'
has "is open" && ok "rm open file -> error" || bad "rm open" "$out"
check "open file kept" "$(field "$(entry "$ROOT" HELLO) " 2) $(fat 433)" "433 $(fat 433)"
[ "$(fat 433)" -ge "$EOC" ] && ok "open file's cluster still allocated" || bad "433 freed"

echo "--- rm: one-cluster file, marker, reuse"
fresh
free0=$(fsinfo_free)
off=$(field "$(entry "$ROOT" HELLO)" 4)
run 'rm HELLO\nls\nexit\n'
check "HELLO gone" "$(entry "$ROOT" HELLO)" ""
body | grep -qx HELLO && bad "ls still lists HELLO" "$out" || ok "ls no longer lists HELLO"
check "cluster 433 free in FAT 1 and 2" "$(fat 433) $(fat 433 1)" "0 0"
check "entry followed by others -> 0xE5" "$(u8 "$off")" 229
check "its long-name entry -> 0xE5" "$(u8 $((off - 32)))" 229
check "FSInfo free count +1" "$(fsinfo_free)" $((free0 + 1))
check "LONGFILE untouched" "$(entry "$ROOT" LONGFILE | cut -d' ' -f1-3)" "32 3 220022"
check "LONGFILE chain intact" "$(words "$(chain 3)")" 430
run 'creat NEW\nopen NEW -w\nwrite NEW "reuse"\nls\nexit\n'
e=$(entry "$ROOT" NEW)
check "freed cluster 433 reused by next write" "$(field "$e" 2)" 433
check "freed directory slot reused by creat" "$(field "$e" 4)" $((off - 32))
body | grep -qx NEW && ok "reused slot lists normally" || bad "ls NEW" "$out"

echo "--- rm: multi-cluster file (LONGFILE, 430 clusters)"
fresh
free0=$(fsinfo_free)
lc=$(chain 3)
run 'rm LONGFILE\nexit\n'
check "all 430 LONGFILE clusters free" "$(not_free "$lc")" 0
check "FSInfo free count +430" "$(fsinfo_free)" $((free0 + 430))
check "HELLO untouched" "$(entry "$ROOT" HELLO | cut -d' ' -f1-3) $(fat 433)" "32 433 10 $(fat 433)"
fats_equal && ok "both FAT copies identical" || bad "FAT copies differ"
fsck_check "fsck clean after rm LONGFILE"

echo "--- rm: fragmented file"
fresh
A=$(rep A 512); B=$(rep B 512)
run "creat FA\ncreat FB\nopen FA -w\nopen FB -w\nwrite FA \"$A\"\nwrite FB \"$B\"
write FA \"$A\"\nwrite FB \"$B\"\nwrite FA \"$A\"\nexit\n"
fa=$(chain "$(field "$(entry "$ROOT" FA)" 2)"); fb=$(chain "$(field "$(entry "$ROOT" FB)" 2)")
check "FA is fragmented" "$(is_fragmented "$fa") $(words "$fa")" "1 3"
run 'rm FA\nopen FB -r\nread FB 1024\nexit\n'
check "every FA cluster free" "$(not_free "$fa")" 0
check "FB chain unchanged" "$(chain "$(field "$(entry "$ROOT" FB)" 2)")" "$fb"
body | grep -qxF "$B$B" && ok "FB data intact" || bad "FB data"
run "creat FC\nopen FC -w\nwrite FC \"$(rep C 1100)\"\nexit\n"
fc=$(chain "$(field "$(entry "$ROOT" FC)" 2)")
check "new file reuses FA's freed clusters" "$fc" "$fa"
fsck_check "fsck clean after fragmented rm"

echo "--- rm: last entry -> 0x00, empty file"
fresh
run 'creat LAST\nexit\n'
off=$(field "$(entry "$ROOT" LAST)" 4)
run 'rm LAST\nls\nexit\n'
check "last entry marked 0x00" "$(u8 "$off")" 0
run 'creat AGAIN\nexit\n'
check "creat reuses the 0x00 slot" "$(field "$(entry "$ROOT" AGAIN)" 4)" "$off"
check "RED still present" "$(field "$(entry "$ROOT" RED)" 2)" 436
free0=$(fsinfo_free)
run 'cd GREEN\nrm F001\nls\nexit\n'
check "rm empty (cluster 0) file" "$(entry 435 F001)" ""
check "empty file frees nothing" "$(fsinfo_free)" "$free0"
body | grep -qx F002 && ok "neighbouring F002 kept" || bad "F002" "$out"

echo "--- rmdir: errors"
fresh
run 'rmdir NOPE\nrmdir HELLO\nrmdir GREEN\nrmdir BLUE\nrmdir\nexit\n'
has "NOPE does not exist" && ok "rmdir nonexistent -> error" || bad "rmdir nonexistent" "$out"
has "HELLO is not a directory" && ok "rmdir on a file -> error" || bad "rmdir file" "$out"
has "GREEN is not empty" && ok "rmdir dir with files -> error" || bad "rmdir GREEN" "$out"
has "BLUE is not empty" && ok "rmdir dir with subdirectory -> error" || bad "rmdir BLUE" "$out"
has "Usage: rmdir" && ok "rmdir without a name -> usage" || bad "rmdir usage" "$out"
check "GREEN chain intact" "$(words "$(chain 435)")" 13
check "BLUE intact" "$(field "$(entry "$ROOT" BLUE)" 2) $(entry 434 BLUE1 | cut -d' ' -f2)" "434 437"
run 'cd BLUE\nrmdir .\nrmdir ..\nexit\n'
[ "$(body | grep -c 'cannot remove')" -eq 2 ] && ok "rmdir . and .. -> error" ||
	bad "rmdir dots" "$out"

echo "--- rmdir: empty directories"
fresh
off=$(field "$(entry 436 RED001)" 4)
run 'cd RED\nrmdir RED001\nls\ncd RED002\nexit\n'
check "RED001 gone" "$(entry 436 RED001)" ""
check "RED001 cluster 470 free" "$(fat 470)" 0
check "RED001 entry -> 0xE5" "$(u8 "$off")" 229
body | grep -qx RED002 && ok "parent RED still lists RED002" || bad "ls RED" "$out"
case $out in *"/RED/RED002/>"*) ok "sibling still navigable" ;; *) bad "cd RED002" "$out" ;; esac
check "RED chain intact" "$(words "$(chain 436)")" 13
run 'mkdir OUTER\ncd OUTER\nmkdir INNER\ncd ..\nrmdir OUTER\ncd OUTER\nrmdir INNER
cd ..\nrmdir OUTER\nls\nexit\n'
has "OUTER is not empty" && ok "dir holding a new subdir -> not empty" || bad "OUTER" "$out"
check "nested dirs removed bottom-up" "$(entry "$ROOT" OUTER)" ""
check "OUTER and INNER clusters free" "$(not_free '582 583')" 0
case $(body | grep -v 'not empty' | tr '\n' ' ') in
	"LONGFILE HELLO BLUE GREEN RED ") ok "root lists the rest" ;;
	*) bad "root after rmdir" "$out" ;;
esac
# BLUE/BLUE1/.../BLUE20 (cluster 456) holds file CONGRATS (cluster 457)
deep=$(k=1; printf 'cd BLUE\\n'; while [ $k -le 20 ]; do printf 'cd BLUE%d\\n' $k; k=$((k+1)); done)
run "${deep}rmdir CONGRATS\nrm CONGRATS\ncd ..\nrmdir BLUE20\nls\nexit\n"
has "CONGRATS is not a directory" && ok "rmdir on a file 21 levels deep -> error" ||
	bad "deep rmdir file" "$out"
check "deep file and dir clusters 457 456 free" "$(not_free '456 457')" 0
case $(body | tr '\n' ' ') in
	*"not a directory . .. ") ok "BLUE19 now holds only . and .." ;;
	*) bad "ls BLUE19" "$out" ;;
esac
check "BLUE1..BLUE19 still allocated" "$(not_free "$(k=437; while [ $k -le 455 ]; do
	printf '%d ' $k; k=$((k+1)); done)")" 19
fsck_check "fsck clean after rmdir"

echo "--- rmdir: multi-cluster and fragmented directories"
fresh
free0=$(fsinfo_free)
run "mkdir MANY\ncd MANY\n$(cmds creat M 20)cd ..\nrmdir MANY\nexit\n"
has "MANY is not empty" && ok "dir with 20 files -> not empty" || bad "MANY not empty" "$out"
mc=$(chain "$(field "$(entry "$ROOT" MANY)" 2)")
check "MANY spans 2 clusters" "$(words "$mc")" 2
run "cd MANY\n$(cmds rm M 20)ls\ncd ..\nrmdir MANY\nexit\n"
check "MANY removed after emptying" "$(entry "$ROOT" MANY)" ""
check "both MANY clusters free" "$(not_free "$mc")" 0
check "FSInfo back to start" "$(fsinfo_free)" "$free0"
run "mkdir FRAG\ncd FRAG\n$(cmds creat G 14)cd ..\ncreat PAD\nopen PAD -w
write PAD \"$(rep P 600)\"\nclose PAD\ncd FRAG\ncreat G15\nexit\n"
fc=$(chain "$(field "$(entry "$ROOT" FRAG)" 2)")
check "FRAG directory is fragmented" "$(is_fragmented "$fc") $(words "$fc")" "1 2"
pc=$(chain "$(field "$(entry "$ROOT" PAD)" 2)")
run "cd FRAG\n$(cmds rm G 15)cd ..\nrmdir FRAG\nopen PAD -r\nread PAD 600\nexit\n"
check "FRAG removed" "$(entry "$ROOT" FRAG)" ""
check "all FRAG clusters free" "$(not_free "$fc")" 0
check "PAD chain intact" "$(chain "$(field "$(entry "$ROOT" PAD)" 2)")" "$pc"
body | grep -qxF "$(rep P 600)" && ok "PAD data intact" || bad "PAD data"
fats_equal && ok "both FAT copies identical" || bad "FAT copies differ"
fsck_check "fsck clean after multi-cluster rmdir"

echo "--- Parts 3/4 still work after deletes"
run 'mkdir NEWDIR\ncd NEWDIR\ncreat X\nopen X -rw\nwrite X "ok"\nlseek X 0\nread X 2\nlsof\nexit\n'
body | grep -qx ok && ok "mkdir/creat/open/write/lseek/read chain works" || bad "parts 3-4" "$out"
fsck_check "fsck clean at end"

echo "---- $pass passed, $fail failed"
[ "$fail" -eq 0 ]
