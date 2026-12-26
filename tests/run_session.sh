#!/bin/sh
# Session tests: what a person sees at the prompt. Each tests/session/NAME.txt
# is typed, line by line, into `mm41 -n --session` -- the prompt's own code
# without readline and the splash screen -- with a throw-away config
# directory; every line is echoed after its prompt and followed by the stack
# listing, and the whole is compared with tests/session/NAME.out.
#   tests/run_session.sh BIN            run
#   UPDATE=1 tests/run_session.sh BIN   regenerate the .out files (review the diff!)
BIN=${1:-./bin/release/mm41}
DIR=$(cd "$(dirname "$0")" && pwd)/session
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT INT TERM
pass=0; fail=0
export LC_ALL=C.UTF-8
for t in "$DIR"/*.txt; do
  name=$(basename "$t" .txt)
  rm -rf "$TMP/cfg"
  XDG_CONFIG_HOME="$TMP/cfg" HOME="$TMP" "$BIN" -n --session < "$t" > "$TMP/$name.actual" 2>&1
  echo "[exit $?]" >> "$TMP/$name.actual"
  if [ -n "$UPDATE" ]; then
    cp "$TMP/$name.actual" "$DIR/$name.out"
  elif diff -u "$DIR/$name.out" "$TMP/$name.actual" > "$TMP/diff"; then
    pass=$((pass + 1))
  else
    fail=$((fail + 1)); echo "FAIL: $name"; cat "$TMP/diff"
  fi
done
[ -n "$UPDATE" ] && echo "session files updated" && exit 0
echo "session: $pass passed, $fail failed"
[ "$fail" -eq 0 ]
