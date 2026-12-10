#!/bin/sh
# view and edit: the editor is a script here, so every path can be driven --
# a changed cell, added rows, a text that cannot be read back, an editor that
# fails, no editor at all; the registers and the words the same way.
#   tests/run_edit.sh BIN
BIN=${1:-./bin/release/mm41}
TMP=$(mktemp -d); trap 'rm -rf "$TMP"' EXIT
export XDG_CONFIG_HOME="$TMP/cfg" HOME="$TMP" TMPDIR="$TMP"
unset VISUAL EDITOR
pass=0; fail=0
ed() {  # ed NAME: writes $TMP/NAME from stdin, an editor that is a shell script taking the file as $1
  { echo '#!/bin/sh'; cat; } > "$TMP/$1"; chmod +x "$TMP/$1"
}
check() {  # name editor expected_status expected_output(stdout and stderr, temp paths as TMP/) input-lines
  name=$1; editor=$2; want_st=$3; want=$4; input=$5
  if [ -n "$editor" ]; then
    out=$(printf '%s\n' "$input" | EDITOR="$TMP/$editor" "$BIN" -n -q - 2>&1); st=$?
  else
    out=$(printf '%s\n' "$input" | "$BIN" -n -q - 2>&1); st=$?
  fi
  out=$(printf '%s\n' "$out" | sed -E 's#/[^ "]*/mm41-[A-Za-z0-9]{6}/#TMP/#g')
  if [ "$st" = "$want_st" ] && [ "$out" = "$want" ]; then pass=$((pass+1)); echo "PASS $name"
  else fail=$((fail+1)); echo "FAIL $name: status $st (wanted $want_st), output:"; printf '%s\n' "$out" | sed 's/^/    /'; echo "  wanted:"; printf '%s\n' "$want" | sed 's/^/    /'; fi
}

ed addrow   <<'S'
echo "7 8 9" >> "$1"
S
ed cell     <<'S'
sed -i.bak 's/^4\.5/0.25/' "$1"
S
ed complex  <<'S'
sed -i.bak 's/6$/(6,-1)/' "$1"
S
ed ragged   <<'S'
echo "7 8" >> "$1"
S
ed word     <<'S'
echo "7 x 9" >> "$1"
S
ed empty    <<'S'
: > "$1"
S
ed fails    <<'S'
exit 3
S
ed nothing  <<'S'
exit 0
S
ed newmat   <<'S'
printf '1, 2\n3, 4\n' >> "$1"
S
ed literal  <<'S'
echo "[1 2 3]" >> "$1"
S
ed literal2 <<'S'
printf '[1.5 2; 3 4;\n 5 6]\n' >> "$1"
S
ed litbad   <<'S'
echo "[1 2; 3 pi]" >> "$1"
S
ed semis    <<'S'
printf '1;2;3\n4;5;6\n' >> "$1"
S
ed show     <<'S'
grep -v '^#' "$1"
S
ed regs     <<'S'
sed -i.bak -e 's/^REG 0 REAL .*/REG 0 REAL 99/' -e '/^REG 1 /d' "$1"
echo 'REG 7 STRING "added"' >> "$1"
echo 'REG 8 MATRIX_REAL 2 2 1 2 3 4' >> "$1"
S
ed regsbad  <<'S'
echo 'REG 5000 REAL 1' >> "$1"
S
ed regsname <<'S'
sed -i.bak -e 's/^REG rate REAL .*/REG rate REAL 3.25/' "$1"
echo 'REG loan.term REAL 360' >> "$1"
echo 'REG note STRING "by hand"' >> "$1"
S
ed regsbadname <<'S'
echo 'REG 2bad REAL 1' >> "$1"
S
ed wordlines <<'S'
cat >> "$1" <<'W'
hyp  dup *      \ a squared
     swap dup * \ b squared
     + sqrt
: cube   dup dup
         * * ;
W
S
ed wordopen <<'S'
printf ': open 1 +\n' >> "$1"
S
ed newlines <<'S'
sed -i.bak '/^clamp *$/d' "$1"
printf 'clamp  dup 10 gt if drop 10 then  \\ not above ten\n       dup 0 lt if drop 0 then\n' >> "$1"
S
ed words    <<'S'
sed -i.bak 's/^double .*/double 2 * 1 +/' "$1"
echo 'triple 3 *' >> "$1"
S
ed wordsbad <<'S'
echo 'broken nosuchword 1 +' >> "$1"
S
ed newword  <<'S'
sed -i.bak 's/^hyp2 *$/hyp2 dup * swap dup * + sqrt/' "$1"
S

check "a row added"        addrow  0 "1.000000 2.000000 3.000000
4.000000 5.000000 6.000000
7.000000 8.000000 9.000000" '[1 2 3; 4 5 6] edit .'
check "a cell changed"     cell    0 "1.000000 2.000000
0.250000 6.000000" '[1 2; 4.5 6] edit .'
check "made complex"       complex 0 "(1.000000,0.000000) (2.000000,0.000000)
(4.500000,0.000000) (6.000000,-1.000000)" '[1 2; 4.5 6] edit .'
check "the text as written" show   0 "  1    2
4.5  0.1
1.000000 2.000000
4.500000 0.100000" '[1 2; 4.5 0.1] edit .'
check "ragged rows"        ragged  1 'Error: edit: line 9: a row of 2 numbers, the first row has 3
  nothing was changed; your text is kept in TMP/matrix.txt
  (put it right and "TMP/matrix.txt" readmat reads it)
1.000000 2.000000 3.000000
4.000000 5.000000 6.000000' '[1 2 3; 4 5 6] edit
.'
check "not a number"       word    1 "Error: edit: line 9: 'x' is not a number (numbers only: no words, no arithmetic)
  nothing was changed; your text is kept in TMP/matrix.txt
  (put it right and \"TMP/matrix.txt\" readmat reads it)
1.000000" '[1 2 3; 4 5 6] edit
depth .'
check "file emptied"       empty   0 "edit: no numbers in the file; nothing was changed
1.000000 2.000000
3.000000 4.000000" '[1 2; 3 4] edit .'
check "editor fails"       fails   0 "edit: the editor reported a failure; nothing was changed
1.000000 2.000000
3.000000 4.000000" '[1 2; 3 4] edit .'
check "nothing changed"    nothing 0 "1.000000 2.000000
3.000000 0.100000" '[1 2; 3 0.1] edit .'
check "no editor set"      ""      1 "Error: edit: no editor: set EDITOR (or VISUAL) to the one you use
1.000000" '[1 2; 3 4] edit
depth .'
check "not a matrix"       nothing 1 "Error: edit: the top of the stack is not a matrix (edit new starts one; edit regs, edit words, edit <name>)" '3 edit'
check "edit new"           newmat  0 "1.000000 2.000000
3.000000 4.000000" 'edit new
.'
check "the calculator's own form" literal 0 "1.000000 2.000000 3.000000" 'edit new
.'
check "its rows by semicolon" literal2 0 "1.500000 2.000000
3.000000 4.000000
5.000000 6.000000" 'edit new
.'
check "a word in that form" litbad 1 "Error: edit new: line 7: 'pi' is not a number (numbers only: no words, no arithmetic)
  nothing was changed; your text is kept in TMP/matrix.txt
0.000000" 'edit new
depth .'
check "semicolons between columns" semis 0 "1.000000 2.000000 3.000000
4.000000 5.000000 6.000000" 'edit new
.'
check "undo after edit"    addrow  0 "1.000000 2.000000 3.000000" '[1 2 3]
edit
undo
.'
check "edit then a command" nothing 0 "| 1 2 |
| 3 4 |" '[1 2; 3 4]
edit pm'
check "view a matrix"      ""      0 "2 x 3 real matrix, rows and columns numbered from 0
           0         1         2
0   1.000000  2.000000  3.500000
1   4.000000  5.000000  6.000000" '[1 2 3.5; 4 5 6] view'
check "edit regs"          regs    0 '4 registers in use
4 numbered and 0 named registers in use; reg rcl view shows a matrix in full
reg  type     value
  0  real     99.000000
  2  complex  (1.000000,2.000000)
  7  string   "added"
  8  matrix   2 x 2  [1.000000 2.000000; 3.000000 4.000000]' '2.5 0 sto "x" 1 sto (1,2) 2 sto
edit regs
view regs'
check "edit regs, bad line" regsbad 1 'Error: 1 line of TMP/registers.txt could not be read and was skipped
  no register was changed; your text is kept in TMP/registers.txt
1 numbered and 0 named registers in use; reg rcl view shows a matrix in full
reg  type     value
  0  real     2.500000' '2.5 0 sto
edit regs
view regs'
check "the registers as written" show 0 'REG 0 REAL 2.5
REG 3 MATRIX_REAL 2 2 1 2 3 4
2 registers in use' '2.5 0 sto [1 2;3 4] 3 sto
edit regs'
check "edit words"         words   0 "2 words defined
11.000000
15.000000" ': double 2 * ;
edit words
5 double .
5 triple .'
check "edit words, bad word" wordsbad 1 "Error: broken: undefined word 'nosuchword'
  (TMP/words.txt, line 8)
  no word was changed; your text is kept in TMP/words.txt
10.000000" ': double 2 * ;
edit words
5 double .'
check "a new word"         newword 0 "5.000000" 'edit hyp2
3 4 hyp2 .'
check "edit regs, names"   regsname 0 '4 registers in use
1 numbered and 3 named registers in use; reg rcl view shows a matrix in full
reg        type     value
  0        real     1.000000
loan.term  real     360.000000
note       string   "by hand"
rate       real     3.250000
360.000000' '1 0 sto 2.5 "rate" sto
edit regs
view regs
"loan.term" rcl .'
check "edit regs, bad name" regsbadname 1 'Error: 1 line of TMP/registers.txt could not be read and was skipped
  no register was changed; your text is kept in TMP/registers.txt
2.500000' '2.5 "rate" sto
edit regs
"rate" rcl .'
check "words over lines"   wordlines 0 "3 words defined
5.000000
27.000000
: hyp dup * \\ a squared
    swap dup * \\ b squared
    + sqrt ;" ': double 2 * ;
edit words
3 4 hyp .
3 cube .
"hyp" usage'
check "a word left open"   wordopen 1 "Error: TMP/words.txt, line 8: definition does not end with ';'
  no word was changed; your text is kept in TMP/words.txt
10.000000" ': double 2 * ;
edit words
5 double .'
check "a new word, two lines" newlines 0 "10.000000
0.000000
7.000000" 'edit clamp
25 clamp .
-3 clamp .
7 clamp .'
check "an old word"        show    0 "double 2 *
10.000000" ': double 2 * ;
edit double
5 double .'
left=$(ls -d "$TMP"/mm41-* 2>/dev/null | wc -l | tr -d ' ')   # seven texts were kept on purpose; nothing else may stay
if [ "$left" = 7 ]; then pass=$((pass+1)); echo "PASS temporary files removed"
else fail=$((fail+1)); echo "FAIL temporary files: $left directories left in $TMP, wanted the 7 kept texts"; fi
echo "edit: $pass passed, $fail failed"
[ "$fail" = 0 ]
