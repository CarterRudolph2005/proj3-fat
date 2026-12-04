#!/bin/sh
# Part 5 black-box tests (write, rename): runs ./bin/filesys on a temporary
# copy of the course image, then checks the image itself with od/dd
# (tests/lib_fat.sh) for sizes, cluster chains, FAT copies and FSInfo.
# Known layout of the course fat32.img (512-byte clusters):
#   HELLO = cluster 433, 10 bytes "Hi there!\n"; its LFN entry is root slot 2
#   BLUE = 434 -> BLUE1 = 437 -> BLUE2 = 438; first free cluster = 582
# Usage (from repo root, after `make`): sh tests/test_part5.sh [clean_image]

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

# rep TEXT N: TEXT repeated N times
rep() { r=""; k=0; while [ "$k" -lt "$2" ]; do r="$r$1"; k=$((k + 1)); done; printf '%s' "$r"; }
# bytes FILE_CLUSTER_CHAIN N: first N bytes of a file, read straight from the image
bytes() {
	for c in $1; do dd if="$IMG" bs="$BPC" skip=$(( $(coff "$c") / BPC )) count=1 2>/dev/null; done |
		head -c "$2"
}
has() { case $(body) in *"$1"*) return 0 ;; *) return 1 ;; esac; }

echo "--- write: permissions and errors"
run 'write HELLO "x"\nexit\n'
has "not opened" && ok "write to unopened file -> error" || bad "unopened" "$out"
run 'write NOPE "x"\nexit\n'
has "does not exist" && ok "write to nonexistent file -> error" || bad "nonexistent" "$out"
run 'open HELLO -r\nwrite HELLO "x"\nexit\n'
has "not opened for writing" && ok "write to -r file -> error" || bad "-r file" "$out"
check "read-only write leaves data alone" "$(bytes 433 9)" "Hi there!"
run 'write BLUE "x"\nexit\n'
has "is a directory" && ok "write to a directory -> error" || bad "directory" "$out"
run 'open HELLO -w\nwrite HELLO "no closing quote\nwrite HELLO\nwrite HELLO two words\nexit\n'
[ "$(body | grep -c 'Usage: write')" -eq 3 ] && ok "malformed write lines -> usage" ||
	bad "malformed write" "$out"
check "malformed writes change nothing" "$(field "$(entry "$ROOT" HELLO)" 3)" 10

echo "--- write: overwrite, middle, end, extend (one cluster)"
fresh
free0=$(fsinfo_free)
run 'open HELLO -rw\nwrite HELLO "HO"\nlsof\nlseek HELLO 4\nwrite HELLO "ZZ"\nlsof\nlseek HELLO 0\nread HELLO 10\nexit\n'
body | grep -q 'HELLO -rw 2 ' && ok "offset advances by length written (0 -> 2)" ||
	bad "offset after write" "$out"
body | grep -q 'HELLO -rw 6 ' && ok "offset after mid-file write (4 -> 6)" ||
	bad "offset after mid write" "$out"
body | grep -qx 'HO tZZre!' && ok "overwrite at 0 and in middle, read back" ||
	bad "overwrite read-back" "$out"
check "overwrite keeps size" "$(field "$(entry "$ROOT" HELLO)" 3)" 10
check "overwrite allocates nothing" "$(fsinfo_free)" "$free0"
run 'open HELLO -rw\nlseek HELLO 10\nwrite HELLO " APPENDED"\nlsof\nexit\n'
check "write at end extends size" "$(field "$(entry "$ROOT" HELLO)" 3)" 19
body | grep -q 'HELLO -rw 19 ' && ok "offset at new end of file" || bad "append offset" "$out"
run 'open HELLO -rw\nlseek HELLO 15\nwrite HELLO "12345678"\nexit\n'
check "overlap-and-extend size" "$(field "$(entry "$ROOT" HELLO)" 3)" 23
check "overlap-and-extend data" "$(bytes 433 23 | tr '\n' '|')" "HO tZZre!| APPE12345678"
check "still one cluster" "$(chain 433)" 433

echo "--- write: empty (creat) file, strings with spaces"
fresh
run 'creat NEW\nopen NEW -w\nwrite NEW "hello  big wide world"\nlsof\nwrite NEW ""\nexit\n'
e=$(entry "$ROOT" NEW); c=$(field "$e" 2)
check "first write gives empty file cluster 582" "$c" 582
check "size of string with spaces" "$(field "$e" 3)" 21
check "data with spaces" "$(bytes "$c" 21)" "hello  big wide world"
check "new cluster marked EOC" "$( [ "$(fat "$c")" -ge "$EOC" ] && echo y)" y
check "FAT copy 2 matches" "$(fat "$c" 1)" "$(fat "$c")"
body | grep -q 'NEW -w 21 ' && ok "offset 21 after write" || bad "offset" "$out"
check "file attribute stays ARCHIVE" "$(field "$e" 1)" 32

echo "--- write: across cluster boundaries"
fresh
free0=$(fsinfo_free)
S=$(rep 0123456789 130)                         # 1300 bytes = 3 clusters
run "creat BIG\nopen BIG -rw\nwrite BIG \"$S\"\nlseek BIG 0\nread BIG 1300\nexit\n"
e=$(entry "$ROOT" BIG); ch=$(chain "$(field "$e" 2)")
check "1300 bytes -> 3 clusters" "$(echo "$ch" | wc -w | tr -d ' ')" 3
check "size 1300" "$(field "$e" 3)" 1300
check "data across 2 boundaries (image)" "$(bytes "$ch" 1300)" "$S"
body | grep -qxF "$S" && ok "data across boundaries (read command)" || bad "read BIG"
check "FSInfo free count -3" "$(fsinfo_free)" $((free0 - 3))
X=$(rep X 25)
run "open BIG -rw\nlseek BIG 500\nwrite BIG \"$X\"\nexit\n"
want=$(printf '%s' "$S" | cut -c1-500)$X$(printf '%s' "$S" | cut -c526-)
check "overwrite spanning one boundary" "$(bytes "$ch" 1300)" "$want"
check "no allocation for in-file write" "$(chain "$(field "$e" 2)")" "$ch"
T=$(rep t 236)
run "open BIG -rw\nlseek BIG 1300\nwrite BIG \"$T\"\nexit\n"
check "fill to exact cluster end (1536)" "$(field "$(entry "$ROOT" BIG)" 3)" 1536
check "exact fill allocates no extra cluster" "$(chain "$(field "$e" 2)")" "$ch"
run 'open BIG -rw\nlseek BIG 1536\nwrite BIG "!"\nexit\n'
check "one byte past boundary -> 4th cluster" "$(chain "$(field "$e" 2)" | wc -w | tr -d ' ')" 4
check "size 1537" "$(field "$(entry "$ROOT" BIG)" 3)" 1537
fats_equal && ok "both FAT copies identical" || bad "FAT copies differ"

echo "--- write: fragmented file"
fresh
A=$(rep A 512); B=$(rep B 512); a=$(rep a 512); b=$(rep b 512); Z=$(rep Z 100)
run "creat FA\ncreat FB\nopen FA -rw\nopen FB -rw\nwrite FA \"$A\"\nwrite FB \"$B\"
write FA \"$a\"\nwrite FB \"$b\"\nwrite FA \"$Z\"\nexit\n"
fa=$(chain "$(field "$(entry "$ROOT" FA)" 2)"); fb=$(chain "$(field "$(entry "$ROOT" FB)" 2)")
check "FA chain is fragmented" "$(is_fragmented "$fa")" 1
check "FA has 3 clusters" "$(echo "$fa" | wc -w | tr -d ' ')" 3
check "FA data" "$(bytes "$fa" 1124)" "$A$a$Z"
Q=$(rep Q 30)
run "open FA -rw\nlseek FA 500\nwrite FA \"$Q\"\nlseek FA 0\nread FA 1124\nopen FB -r\nread FB 1024\nexit\n"
want=$(rep A 500)$Q$(rep a 494)$Z
body | grep -qxF "$want" && ok "write across a fragment gap, read back" || bad "fragment write"
body | grep -qxF "$B$b" && ok "interleaved file FB untouched" || bad "FB changed"
check "FA size unchanged by in-file write" "$(field "$(entry "$ROOT" FA)" 3)" 1124
fats_equal && ok "both FAT copies identical" || bad "FAT copies differ"
fsck_check "fsck clean after writes"

echo "--- rename"
fresh
lfn=$(( $(coff "$ROOT") + 64 ))                 # HELLO's long-name entry
run 'rename HELLO HI\nls\nopen HI -r\nread HI 10\nexit\n'
e=$(entry "$ROOT" HI)
check "renamed file keeps cluster and size" "$(field "$e" 2) $(field "$e" 3)" "433 10"
check "renamed file keeps attribute" "$(field "$e" 1)" 32
check "old name gone" "$(entry "$ROOT" HELLO)" ""
body | grep -qx 'HI' && ok "ls shows HI" || bad "ls after rename" "$out"
body | grep -qx 'Hi there!' && ok "contents unchanged after rename" || bad "rename read" "$out"
check "stale long name retired (0xE5)" "$(u8 "$lfn")" 229
run 'rename BLUE SKY\ncd SKY\nls\ncd BLUE1\nls\nexit\n'
check "renamed directory keeps cluster" "$(field "$(entry "$ROOT" SKY)" 2)" 434
case $(body | tr '\n' ' ') in
	". .. BLUE1 . .. BLUE2 ") ok "renamed directory still navigable" ;;
	*) bad "cd into renamed dir" "$out" ;;
esac
run 'rename NOPE X\nexit\n'
has "does not exist" && ok "rename nonexistent -> error" || bad "rename nonexistent" "$out"
run 'open HI -r\nrename HI HEY\nexit\n'
has "is open" && ok "rename open file -> error" || bad "rename open" "$out"
check "open file not renamed" "$(entry "$ROOT" HEY)" ""
run 'rename HI GREEN\nrename HI hi\nexit\n'
[ "$(body | grep -c 'already exists')" -eq 2 ] && ok "rename onto existing name -> error" ||
	bad "rename existing" "$out"
check "GREEN untouched" "$(field "$(entry "$ROOT" GREEN)" 2)" 435
run 'rename HI abcdefghijk\nexit\n'
check "11-char lowercase name stored uppercase" "$(field "$(entry "$ROOT" ABCDEFGHIJK)" 2)" 433
run 'rename ABCDEFGHIJK ABCDEFGHIJKL\nrename ABCDEFGHIJK A.TXT\nrename ABCDEFGHIJK A*B
exit\n'
[ "$(body | grep -c 'invalid name')" -eq 3 ] && ok "invalid new names rejected" ||
	bad "invalid names" "$out"
run 'cd SKY\nrename . X\nrename .. X\nrename BLUE1\nexit\n'
[ "$(body | grep -c 'cannot rename')" -eq 2 ] && ok "rename . and .. -> error" ||
	bad "rename dots" "$out"
has "Usage: rename" && ok "rename with one argument -> usage" || bad "rename usage" "$out"
fsck_check "fsck clean after renames"

echo "--- mv (Canvas spec): rename, move into a directory, errors"
fresh
free0=$(fsinfo_free)
run 'mv HELLO HI\nls\nexit\n'
check "mv to a new name renames (cluster kept)" "$(field "$(entry "$ROOT" HI)" 2)" 433
check "mv rename: old name gone" "$(entry "$ROOT" HELLO)" ""
hoff=$(field "$(entry "$ROOT" HI)" 4)
run 'mv HI BLUE\ncd BLUE\nls\nopen HI -r\nread HI 10\nexit\n'
check "file moved out of root" "$(entry "$ROOT" HI)" ""
e=$(entry 434 HI)
check "file now in BLUE with same cluster and size" "$(field "$e" 2) $(field "$e" 3)" "433 10"
check "old root slot freed (0xE5)" "$(u8 "$hoff")" 229
body | grep -qx 'Hi there!' && ok "moved file reads back" || bad "read moved file" "$out"
run 'mv RED BLUE\ncd BLUE\ncd RED\nls\ncd ..\nls\nexit\n'
check "directory moved into BLUE" "$(field "$(entry 434 RED)" 2)" 436
check "moved dir's .. now points to BLUE (434)" "$(field "$(entry 436 ..)" 2)" 434
case $(body | tr '\n' ' ') in
	*"RED099 RED100 . .. BLUE1 HI RED "*) ok "cd into moved dir and back out via .." ;;
	*) bad "navigate moved dir" "$out" ;;
esac
run 'cd BLUE\nmv RED ..\nexit\n'
check "dir moved back to root with mv NAME .." "$(field "$(entry "$ROOT" RED)" 2)" 436
check "its .. points to root again (0)" "$(field "$(entry 436 ..)" 2)" 0
check "BLUE no longer lists RED" "$(entry 434 RED)" ""
check "pure moves allocate nothing" "$(fsinfo_free)" "$free0"
run 'mv NOPE BLUE\nmv GREEN LONGFILE\nmv GREEN GREEN\nmv GREEN .\nmv GREEN ..\nmv . BLUE
mv GREEN\nexit\n'
has "NOPE does not exist" && ok "mv nonexistent -> error" || bad "mv nonexistent" "$out"
has "LONGFILE is a file" && ok "mv onto an existing file -> error" || bad "mv onto file" "$out"
has "into itself" && ok "mv a directory into itself -> error" || bad "mv into itself" "$out"
has "already in this directory" && ok "mv NAME . -> error" || bad "mv dot" "$out"
has "root directory has no parent" && ok "mv NAME .. at root -> error" || bad "mv .. root" "$out"
has "cannot move ." && ok "mv . -> error" || bad "mv . src" "$out"
has "Usage: mv" && ok "mv with one argument -> usage" || bad "mv usage" "$out"
check "LONGFILE untouched by failed mv" "$(entry "$ROOT" LONGFILE | cut -d' ' -f1-3)" "32 3 220022"
run 'creat DUP\ncd BLUE\ncreat DUP\ncd ..\nmv DUP BLUE\nopen LONGFILE -r\nmv LONGFILE BLUE
cd BLUE\ncreat INNER\nopen INNER -r\ncd ..\nmv BLUE GREEN\nrename BLUE SKY\nexit\n'
has "DUP already exists in BLUE" && ok "mv into dir holding the same name -> error" ||
	bad "mv duplicate" "$out"
has "LONGFILE is open" && ok "mv open file -> error" || bad "mv open" "$out"
[ "$(body | grep -c 'file inside BLUE is open')" -eq 2 ] &&
	ok "mv/rename a directory with an open file inside -> error" || bad "open inside" "$out"
check "nothing moved by failed mvs" "$(field "$(entry "$ROOT" BLUE)" 2)" 434
run "mkdir BOX\n$(k=1; while [ $k -le 15 ]; do printf 'creat B%02d\\n' $k; k=$((k + 1)); done)"\
"$(k=1; while [ $k -le 15 ]; do printf 'mv B%02d BOX\\n' $k; k=$((k + 1)); done)cd BOX\nls\nexit\n"
check "moving 15 files grows BOX to a 2nd cluster" \
	"$(chain "$(field "$(entry "$ROOT" BOX)" 2)" | wc -w | tr -d ' ')" 2
[ "$(body | grep -c '^B[0-9][0-9]$')" -eq 15 ] && ok "all 15 moved files listed in BOX" ||
	bad "ls BOX" "$out"
fats_equal && ok "both FAT copies identical" || bad "FAT copies differ"
fsck_check "fsck clean after mv tests"

echo "--- integration: creat, write, close, rename, reopen, read, rm"
fresh
run 'creat NOTE\nopen NOTE -w\nwrite NOTE "integration test data"\nclose NOTE
rename NOTE MEMO\nopen MEMO -r\nread MEMO 100\nlsof\nclose MEMO\nexit\n'
body | grep -qx 'integration test data' && ok "data survives close/rename/reopen" ||
	bad "integration read" "$out"
e=$(entry "$ROOT" MEMO); c=$(field "$e" 2); off=$(field "$e" 4)
run 'rm MEMO\nls\nlsof\nexit\n'
check "MEMO gone" "$(entry "$ROOT" MEMO)" ""
check "MEMO cluster freed" "$(fat "$c")" 0
check "MEMO entry was last -> marked 0x00" "$(u8 "$off")" 0
has "No files opened" && ok "open file table empty" || bad "lsof" "$out"
fsck_check "fsck clean after integration run"

echo "---- $pass passed, $fail failed"
[ "$fail" -eq 0 ]
