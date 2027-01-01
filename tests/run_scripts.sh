#!/bin/sh
# Scripting interface: exit statuses, -q -p -x, script arguments, `.`, `exit`, stdin.
#   tests/run_scripts.sh BIN
BIN=${1:-./bin/release/mm41}
TMP=$(mktemp -d); trap 'rm -rf "$TMP"' EXIT
export XDG_CONFIG_HOME="$TMP/cfg" HOME="$TMP"
pass=0; fail=0
check() {  # name expected_status expected_stdout command...
  name=$1; want_st=$2; want_out=$3; shift 3
  out=$("$@" 2>"$TMP/err"); st=$?
  if [ "$st" = "$want_st" ] && [ "$out" = "$want_out" ]; then pass=$((pass+1)); echo "PASS $name"
  else fail=$((fail+1)); echo "FAIL $name: status $st (wanted $want_st), stdout [$out] (wanted [$want_out]), stderr: $(cat "$TMP/err" | head -2)"; fi
}
cat > "$TMP/loan.mm41" <<'S'
#!/usr/bin/env mm41
# amount rate years -- monthly payment
clrtvm 12 * n 12 / i% pv 0 fv ?pmt chs .
S
cat > "$TMP/fail.mm41" <<'S'
1 0 /
"after" .
S
cat > "$TMP/lines.mm41" <<'S'
#!/usr/bin/env mm41
# a b -- the hypotenuse
: hyp  dup *        \ a squared
       swap dup *   \ b squared
       + sqrt ;
hyp .
S
cat > "$TMP/open.mm41" <<'S'
: hyp  dup *
       swap dup * + sqrt
"after" .
S
check "script args"        0 "1798.651575" "$BIN" -n "$TMP/loan.mm41" 300000 6 30
check "script -p"          0 "5.000000"    "$BIN" -n -p -e "2 3 +"
check "matrix -p"          0 "2.000000 4.000000
6.000000 8.000000" "$BIN" -n -p -e "[1 2; 3 4] 2 *"
check "dot prints plain"   0 "hello
0.333333" "$BIN" -n -q -e '"hello" . 1 3 / .'
check "error status"       1 "after"       "$BIN" -n "$TMP/fail.mm41"
check "-x stops"           1 ""            "$BIN" -n -x "$TMP/fail.mm41"
check "exit status"        7 ""            "$BIN" -n -q -e "7 exit" -e '"no" .'
check "stdin dash"         0 "6.000000"    sh -c "echo '2 3 * .' | '$BIN' -n -q -"
check "missing file"       2 ""            "$BIN" -n -q "$TMP/nothere.mm41"
check "usage error"        2 ""            "$BIN" -n --bogus
check "env"                0 "$TMP"        "$BIN" -n -q -e '"HOME" env .'
check "env unset"          1 ""            "$BIN" -n -q -e '"MM41_NO_SUCH_VAR" env'
check "comment lines"      0 "4.000000"    sh -c "printf '# c\n  # c\n2 2 + .\n' | '$BIN' -n -q -"
check "double dash"        0 "0.028643"    "$BIN" -n -p -- "$TMP/loan.mm41" 1 2 3
check "definition over lines" 0 "5.000000" "$BIN" -n "$TMP/lines.mm41" 3 4
check "definition left open" 1 ""        "$BIN" -n -q "$TMP/open.mm41"
check "and the message names the file" 0 "Error: $TMP/open.mm41: the definition of 'hyp' has no closing ';'" sh -c "'$BIN' -n -q '$TMP/open.mm41' 2>&1 >/dev/null | head -1"
check "-e lines of one word" 0 "9.000000" "$BIN" -n -q -e ": sq dup" -e "* ;" -e "3 sq ."
check "-e left open"       1 ""          "$BIN" -n -q -e ": sq dup"
check "named register"     0 "0.500000"  "$BIN" -n -q -e '6 "rate" sto' -e '"rate" rcl 12 / .'
check "registers file keeps names" 0 "Registers in use: 0 of 1000 numbered, 0 named
Registers in use: 2 of 1000 numbered, 4 named
  numbered: 7 999
  named:    loan.term m note price
360.000000
-2.000000
kept
1.500000
8.000000" sh -c "'$BIN' -n -q -e '360 \"loan.term\" sto [1 2;3 4] \"m\" sto \"kept\" \"note\" sto 1.5d \"price\" sto 8 999 sto (1,2) 7 sto' -e 'saveregs clregs pr loadregs pr' -e '\"loan.term\" rcl . \"m\" rcl det . \"note\" rcl . \"price\" rcl . 999 rcl .' | grep -v '^Registers \(saved\|loaded\)'"
# The splash: every line of its frame as wide as the top, on an ordinary day
# and on the first of January (the frame's lines, less the continuation bytes
# of UTF-8, counted by width).
frame() { "$BIN" --splash "$1" | grep -e '│' -e '┌' -e '└' | LC_ALL=C tr -d '\200-\277' | LC_ALL=C awk '{ w[length($0)]++ } END { for (k in w) printf "%d lines of %d\n", w[k], k }'; }
check "splash frame"       0 "12 lines of 51" frame 06-15
check "splash frame, 1 January" 0 "12 lines of 51" frame 01-01
check "splash day missing" 2 ""            "$BIN" --splash
echo "scripts: $pass passed, $fail failed"
[ "$fail" = 0 ]
