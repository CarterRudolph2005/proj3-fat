#!/bin/sh
# Part 1 black-box tests: runs ./bin/filesys and checks its behavior.
# Expected values come from a manual hexdump of the course fat32.img.
# Usage (from repo root, after `make`): sh tests/test_part1.sh [clean_image]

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

# last integer on each output line, joined by spaces
nums() {
	printf '%s\n' "$1" | sed -n \
		's/^\(.*[^0-9]\)\{0,1\}\([0-9][0-9]*\)[^0-9]*$/\2/p' | tr '\n' ' '
}

# --- mount ---
run 'exit\n'
[ "$rc" -ne 0 ] && ok "no image argument -> nonzero exit" || bad "no image argument" "$out"

run 'exit\n' "$TMP/does_not_exist.img"
[ "$rc" -ne 0 ] && ok "missing image -> nonzero exit" || bad "missing image" "$out"

run 'exit\n' "$IMG" extra
[ "$rc" -ne 0 ] && ok "too many arguments -> nonzero exit" || bad "too many arguments" "$out"

run 'exit\n' "$IMG"
case $out in
	*"fat32.img/>"*) ok "prompt shows fat32.img/>" ;;
	*) bad "prompt should contain fat32.img/>" "$out" ;;
esac

# --- info ---
want="2 512 1 129022 129152 67108864"
run 'info\nexit\n' "$IMG"
case " $(nums "$out")" in
	*" $want "*) ok "info prints $want in order" ;;
	*) bad "info: expected $want in order" "$out" ;;
esac

run 'info extra\nexit\n' "$IMG"
case " $(nums "$out")" in
	*" $want "*) bad "info with extra argument should be an error" "$out" ;;
	*) ok "info with extra argument -> no info output" ;;
esac

# --- exit ---
run 'exit\ninfo\n' "$IMG"
[ "$rc" -eq 0 ] && ok "exit -> status 0" || bad "exit status was $rc" "$out"
case $out in
	*129022*) bad "commands after exit still ran" "$out" ;;
	*) ok "nothing runs after exit" ;;
esac

# --- input handling ---
run 'info\n' "$IMG"
[ "$rc" -eq 0 ] && ok "end of input without exit -> clean stop" \
	|| bad "end of input: status $rc (143 = hung, killed)" "$out"

run '\n   \ninfo\nexit\n' "$IMG"
case " $(nums "$out")" in
	*" $want "*) ok "blank lines are ignored" ;;
	*) bad "blank lines broke the loop" "$out" ;;
esac

run 'bogus\nexit\n' "$IMG"
[ -n "$(printf '%s\n' "$out" | grep -iv '^fat32.img/> *$' | grep -i 'bogus\|error\|unknown')" ] \
	&& ok "unknown command prints an error" || bad "unknown command: no error" "$out"

# --- image untouched ---
cmp -s "$CLEAN" "$IMG" && ok "image unchanged after all runs" || bad "image was modified"

echo "---- $pass passed, $fail failed"
[ "$fail" -eq 0 ]
