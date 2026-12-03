#!/bin/sh
# Part 2 black-box tests (cd, ls): runs ./bin/filesys and checks its behavior.
# Expected values come from a manual hexdump of the course fat32.img:
#   root (cluster 2):    LONGFILE HELLO BLUE GREEN RED      (no . / .. on disk)
#   BLUE (434):          . ..(->0) BLUE1(437)
#   BLUE1 (437):         . ..(->434) BLUE2(438)
#   GREEN (435->458..):  . .. F001..F100  (spans several clusters)
# Usage (from repo root, after `make`): sh tests/test_part2.sh [clean_image]

BIN=./bin/filesys
CLEAN=${1:-../fat32_clean.img}
TMP=$(mktemp -d)
IMG="$TMP/fat32.img"
pass=0
fail=0
trap 'rm -rf "$TMP"' EXIT

[ -x "$BIN" ] || { echo "missing $BIN (run make)"; exit 2; }
[ -f "$CLEAN" ] || { echo "missing clean image: $CLEAN"; exit 2; }
cp "$CLEAN" "$IMG" && chmod u+w "$IMG"

ok()  { pass=$((pass + 1)); echo "PASS  $1"; }
bad() {
	fail=$((fail + 1)); echo "FAIL  $1"
	[ -n "$2" ] && printf '%s\n' "$2" | sed 's/^/      /'
}

# run INPUT [ARGS...]: feed INPUT on stdin, kill after 3s; sets $out and $rc
run() {
	input=$1; shift
	printf '%b' "$input" | "$BIN" "$@" > "$TMP/out" 2>&1 &
	pid=$!
	( sleep 3; kill "$pid" 2>/dev/null ) &
	timer=$!
	wait "$pid"; rc=$?
	kill "$timer" 2>/dev/null
	wait "$timer" 2>/dev/null
	out=$(cat "$TMP/out")
}

# every prompt printed, in order, space-separated
prompts() {
	printf '%s\n' "$out" | grep -o 'fat32\.img[A-Z0-9/]*/>' | tr '\n' ' '
}

# everything except prompts, one token per non-empty line, space-separated
body() {
	printf '%s\n' "$out" | sed 's#fat32\.img[A-Z0-9/]*/> ##g' | grep -v '^$' | tr '\n' ' '
}

# expect NAME WANT GOT
expect() {
	[ "$3" = "$2" ] && ok "$1" || bad "$1" "want: $2
got:  $3"
}

ROOT="LONGFILE HELLO BLUE GREEN RED "

# --- ls ---
run 'ls\nexit\n' "$IMG"
expect "ls at root lists on-disk entries only" "$ROOT" "$(body)"

run 'ls extra\nexit\n' "$IMG"
case $(body) in
	*LONGFILE*) bad "ls with argument should be an error" "$out" ;;
	*) ok "ls with argument -> usage, no listing" ;;
esac

run 'cd GREEN\nls\nexit\n' "$IMG"
g=$(body)
n=$(printf '%s' "$g" | wc -w | tr -d ' ')
case $g in
	". .. F001 F002 "*" F099 F100 ") [ "$n" -eq 102 ] && ok "ls GREEN follows the cluster chain (102 entries)" \
		|| bad "ls GREEN: expected 102 entries, got $n" "$g" ;;
	*) bad "ls GREEN: wrong order or contents" "$g" ;;
esac

# (one prompt is printed before every input line, including ls and exit)
R='fat32.img/>' B='fat32.img/BLUE/>' B1='fat32.img/BLUE/BLUE1/>' B2='fat32.img/BLUE/BLUE1/BLUE2/>'

# --- the walk: BLUE -> BLUE1 -> .. -> .. ---
#        cd BLUE  ls    cd BLUE1  ls     cd ..  ls    cd ..  ls    exit
run 'cd BLUE\nls\ncd BLUE1\nls\ncd ..\nls\ncd ..\nls\nexit\n' "$IMG"
expect "walk: prompts" "$R $B $B $B1 $B1 $B $B $R $R " "$(prompts)"
expect "walk: listings (BLUE, BLUE1, BLUE, root)" \
	". .. BLUE1 . .. BLUE2 . .. BLUE1 $ROOT" "$(body)"

run 'cd BLUE\ncd BLUE1\ncd BLUE2\nls\nexit\n' "$IMG"
expect "three levels deep" "$R $B $B1 $B2 $B2 " "$(prompts)"

run 'cd blue\nexit\n' "$IMG"
expect "cd is case-insensitive, prompt shows on-disk name" "$R $B " "$(prompts)"

run 'cd .\nls\ncd BLUE\ncd .\nls\nexit\n' "$IMG"
expect "cd . stays put (root and subdir)" "$R $R $R $B $B $B " "$(prompts)"
expect "cd . listings unchanged" "$ROOT. .. BLUE1 " "$(body)"

# --- errors: message printed, nothing changes ---
err_case() {  # err_case NAME INPUT
	run "$2"'ls\nexit\n' "$IMG"
	p=$(prompts); b=$(body)
	case $p in *BLUE*|*GREEN*|*HELLO*) bad "$1: cwd changed" "$out"; return ;; esac
	case $b in
		*rror*"$ROOT"|*sage*"$ROOT") ok "$1" ;;
		*) bad "$1: expected error then unchanged root listing" "$out" ;;
	esac
}
err_case "cd .. at root -> error" 'cd ..\n'
err_case "cd to a file -> error" 'cd HELLO\n'
err_case "cd to missing name -> error" 'cd NOPE\n'
err_case "cd invalid name -> error" 'cd A.B\n'
err_case "cd too-long name -> error" 'cd ABCDEFGHIJKL\n'
err_case "cd with no argument -> usage" 'cd\n'
err_case "cd with two arguments -> usage" 'cd BLUE GREEN\n'

# --- mount sanity check (new) ---
dd if=/dev/zero of="$TMP/zero.img" bs=1024 count=64 2>/dev/null
run 'exit\n' "$TMP/zero.img"
[ "$rc" -ne 0 ] && ok "non-FAT32 image -> refused at mount" || bad "zero-filled image was mounted" "$out"

# --- image untouched ---
cmp -s "$CLEAN" "$IMG" && ok "image unchanged after all runs" || bad "image was modified"

echo "---- $pass passed, $fail failed"
[ "$fail" -eq 0 ]
