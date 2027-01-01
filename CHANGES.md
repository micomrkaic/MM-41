# MM-41 changes

## MM-41 2.10.1

- The splash drew a broken frame on one day of the year, when its wordmark
  is a longer one: the mark was laid out at double size whatever its
  length, and the rows came out wider than the frame's top. A mark that
  does not fit at double size is now drawn at single size in the same
  frame. `mm41 --splash MM-DD` draws the splash of a day, and
  `tests/run_scripts.sh` checks that every line of the frame has the
  frame's width.

## MM-41 2.10

- **Results by name.** After a command that leaves several things on the
  stack, the listing at the prompt says which is which:

      MM-41>> [5.1 4.9 5.6 5.8] [6.0 6.3 5.9 6.8 7.1] ttest2
      [0] ℝ tstat: -3.425572
      [1] ℝ df: 6.983423
      [2] ℝ p: 0.011092

  The names are the right-hand side of the command's stack picture. They
  belong to the display, not to the values, as on the HP-41, where a label
  was text in ALPHA over a bare number in X: nothing is attached to a
  stack item, nothing goes into a register or a file with it, and there is
  no second stack to keep in step. One small record holds the names of
  what the last command left; every token clears it before it runs.
- So the names are those of the last command of the line, they are shown
  for that one listing, and the next line takes them away. What a command
  hands back as it got it (`swap`, the matrix under `dim`'s rows and cols)
  is not named, nor is a single result. A word of yours shows the names of
  the command it ends with. Named now: the tests, `logrank`, the fits that
  leave a likelihood, `eig`, `svd`, `dim`, `split_c`, `r>p`, `p>r`,
  `gcdest`, `gcpoint`, `edmy`, `olstab`.
- Prompt only. Scripts, `-f`, `-e` and `ps` print the stack as before.
  `labels` turns the names off and on again (kept in `config.txt`). The
  `hp41` skin shows a named result the 41's way, `P=0.011092`; the `hp48`
  skins the 48's, `p: .011092`.
- **`mm41 --audit-pictures`**, run by `make test`: every command's example
  is executed on a scratch stack and the stack must grow by what the
  command's picture says. 439 of the 496 commands can be checked this way
  (the rest reach outside the session or need a word of the reader's), and
  all 439 pictures hold. The audit found two faults of another kind: the
  example of `hplot` did not run (`1000 normrnd`, which lacked the mean and
  the deviation), and `help ptxt` ran its example and so wrote a file
  `fig.txt` into the current directory. Both are fixed; `help` no longer
  runs an example that reads or writes a file.
- For the tests, `mm41 --session` runs the prompt's own code over standard
  input, and `tests/run_session.sh` compares what a person would see with
  a recorded session.

## MM-41 2.9

Four things the HP-41's pacs had and MM-41 did not.

- **Statistical tests** (`stat` 1.1), after the Stat Pac. Each leaves its
  statistic, the degrees of freedom and the two-sided p, the p on top:
  `v mu ttest`, `x y ttest2` (Welch: variances free to differ), `x y
  ttest2eq` (one pooled variance, the classical test), `x y ttestpair`;
  `M chi2test` for a table of counts and `obs exp chi2gof` for goodness of
  fit (the expected values are scaled to the observed total, so counts and
  proportions both do; a warning when an expected count is below 5);
  `y g anova -- F df1 df2 p`, one-way, with the group of each value in a
  second vector so that groups need not be of a size, and `anovatab`, which
  prints the table; `x y spearman` and `v rank`. Also `x y n polyfit`, the
  least-squares polynomial, with its coefficients as `pval` and `roots`
  take them. The golden test carries scipy's numbers for the same data.
- **Great circles** (new module `nav`), the core of the Navigation Pac:
  `gcdist` (km), `gcbearing` (degrees from north), `gcpoint` (a point a
  fraction of the way) and `gcdest` (where a bearing and a distance lead).
  A place is latitude and longitude in decimal degrees; a zone name after
  it is skipped, so the location words of `std` work as they are:
  `alexandria kranj gcdist` is 7109.41. The Earth is a sphere of its mean
  radius, right to about half a percent against the ellipsoid.
- **Whole numbers as bits** (new module `bits`), after the Advantage Pac's
  Boolean logic: `band bor bxor bnot`, `shl shr`, `rol ror`, `bit`,
  `bitcount`, `signed`, in a word of 32 bits or whatever `n setwsize` says,
  1 to 53 (a real holds every whole number only up to 2^53). A negative
  number stands for its two's complement. `0 bnot >hex` is "FFFFFFFF".
- **Strings** (`strings` 1.1), after the Extended Functions module:
  `s sub spos` (position, -1 if absent), `s old new srep`, `strim`, `chr`
  and `asc` (Unicode code points, written as UTF-8), `num2str` (a number as
  the stack shows it), `x n fix2str` (n digits after the point; exact for a
  decimal) and `str2num`, which reads a number and nothing else.
- `help nav`, `help bits`, a longer `help stat`; manual sections for each;
  four more steps in the tutorial.

## MM-41 2.8

A new module, `mathpac`: the rest of the HP-41C Math Pac. Of the pac's ten
programs seven already had counterparts here (matrices, the root finder,
polynomials, integration, differential equations, complex operations,
hyperbolics); these are the other three, as commands instead of prompting
programs. The worked examples of the pac's handbook are in
`tests/golden/mathpac.rpn` and give the handbook's numbers.

- **Triangle solutions.** `a b c sss`, `a C b sas`, `A c B asa`, `a B A
  saa`, `a b A ssa`, named after the parts in the order typed. The result
  is a 2×3 matrix, the sides a b c over the angles A B C opposite them;
  `trishow` prints it with the angles in degrees as well, `triarea` is its
  area. Where two sides and an angle fit two triangles, `ssa` gives the one
  with B acute and `ssa2` the other. Parts that close no triangle are an
  error that says why.
- **Coordinate transformations.** A second set of axes is selected once:
  `[x0 y0] theta setframe` in the plane, `[x0 y0 z0] [a b c] theta
  setframe3` in space (a turn about an axis, right-hand rule). After that
  `toframe` and `fromframe` take a point, or a matrix with a point in each
  row; `frame` prints the frame in use.
- **Fourier series.** `v k fourier` computes a_k and b_k for the
  frequencies 0 to k from the samples of one period; `fourpolar` gives
  amplitudes and phases, `ser t fourval` evaluates the series at a time
  counted in periods, and `@f n fsample` makes the samples from a word.
  Unlike the pac, which stopped at ten pairs, it goes to the highest
  frequency the samples can tell apart, N/2.
- With them, the conversions that were keys on the 41 itself: `x y r>p`,
  `r theta p>r`, `d>r`, `r>d`. MM-41 has no degrees mode and this release
  does not add one: angles are radians, and `30 d>r` is thirty degrees.
- And **number bases**, which the HP-41C Math Pac did not have but the
  HP-65 and HP-67 Math Pacs did: `x base >base` writes a number in a base
  from 2 to 36 as a string, `s base base>` reads one, `>hex` and `hex>` are
  the pair for base 16. Fractions are carried as far as a real holds them;
  beyond 2^53 both say so instead of printing digits that are not there.
- `help mathpac`, a chapter in the manual, a sixteenth chapter in the
  tutorial.

## MM-41 2.7

- **Named registers.** A string in the place of the register number names
  a register: `6.5 "rate" sto` makes it, `"rate" rcl` reads it, `"rate"
  clreg` empties it. A name is a letter, then letters, digits, `_` and
  `.`, at most 31 characters, case sensitive; since it only appears in
  quotes it cannot clash with a command or a word. There is no limit on
  their number. Tab completes a name after the opening quote. The `std`
  storage arithmetic works on a name as on a number (`5 "count" sto_add`),
  and `saveregs`, `loadregs`, `view regs` and `edit regs` carry the names.
- **Groups instead of banks.** Names that begin alike are a group:
  `view regs loan.` lists `loan.amount`, `loan.rate`, `loan.term` and
  nothing else (`"loan." viewgroup` as a command). That is all a bank of
  registers would have given, without a current-bank state to lose track
  of.
- **1000 numbered registers**, 0–999, in place of 64. `reg clreg` empties
  one register, by number or name (new; `clregs` still empties all). `pr`
  no longer draws a grid of 64 boxes: it says how many are in use and
  lists the numbers, as ranges, and the names.
- **Definitions over several lines.** A line with `:` and no `;` opens a
  definition; the prompt turns to `...>` and the lines belong to the word
  up to the one with the `;`. The lines and their comments are kept:
  `"name" usage`, `listwords`, `savewords`, `edit <name>` and `edit words`
  show the word as it was written (runs of blanks reduced to one). The
  same holds in scripts, in word modules and in the files `edit` opens;
  in the `name body` form of those files an indented line continues the
  word above. A matrix literal may go over lines inside a definition, a
  string may not.
- An empty line gives an unfinished definition up: the way out at the
  prompt when the `;` was forgotten (Ctrl-D does the same), an error in a
  script, as is a definition still open when the script ends. The name is
  checked on its own line, so a taken name is refused before the body is
  typed.
- The tutorial has both: a three-line word in chapter 3 and named
  registers in chapter 4. A lesson can now ask for several lines.
- `"name" delword` deletes a word by name, which is what the help and the
  manual had been saying; the number from `listwords` still works.

What behaves differently from 2.6.1:

- A `\` or `#` comment ends with its line. Inside a definition it used to
  swallow the rest of the body, which on one line was the same thing.
- A line beginning with `:` that has no `;` used to be an error at once;
  now it waits for the rest. The message comes with the empty line, or at
  the end of the script.
- A comment may follow the `;` of a definition on the same line.
- In `user_words.txt` and in word modules a line that begins with a blank
  now continues the word on the line above. Files written by `savewords`
  never had such lines.
- `pr` prints differently, and the messages of `sto` and `rcl` for a bad
  register are reworded (they name the range and the named form).
- `rcl` with a string used to be a type error; it now looks for the
  register of that name.

## MM-41 2.6.1

- **`edit` reads the calculator's own matrix form.** Typing `[1 2 3]` or
  `[1 2; 3 4]` into the editor, as one would at the prompt, was refused as
  "not a number". With a bracket anywhere in the text the brackets are
  now punctuation and a semicolon ends a row; without one a semicolon
  still separates numbers, as in a table pasted from a spreadsheet. The
  instructions at the top of the file say so, and the message for a word
  or an expression in the table says that entries are numbers only.

## MM-41 2.6

- **`view`.** The top of the stack in full: a matrix as a table with its
  rows and columns numbered from 0, in the display format (`setprec`,
  `sfs`). When the table is taller or wider than the screen it opens in
  the pager; `less` scrolls sideways a column at a time instead of
  wrapping, shows the size as its prompt and, from version 600, holds the
  row and column numbers in place. `view regs` (`viewregs`) lists the
  registers in use with type and value; `view words` is `listwords`.
- **`edit`.** The matrix on top of the stack in your own editor
  (`$VISUAL`, `$EDITOR`, `vi` at a terminal) as a text table, one row per
  line, every number written so that it reads back exactly. Change
  numbers, add or delete rows and columns, write `(re,im)` for a complex
  entry; save and quit and the table replaces the matrix (`undo` restores
  it). `edit new` starts a matrix from an empty file. `edit regs`
  (`editregs`) opens the registers one per line in the form `saveregs`
  writes; `edit words` (`editwords`) all your words; `edit <name>` one
  word, new or old.
- An edit never half-applies: a text that cannot be read back (rows of
  unequal length, something that is not a number, a word that does not
  compile, a register line that makes no sense) changes nothing, the
  message names the line, and the text is kept in a file. An emptied file
  or an editor that exits with an error abandons the edit. Without a
  terminal and without `$EDITOR`, `edit` is an error.
- Neither is a second user interface: the pager and the editor are the
  ones you already have, everything stays line-oriented, and
  `tests/run_edit.sh` drives every path with a script as the editor. The
  browser build has no editor and says so; `view` prints there.

## MM-41 2.5.1

- **Time strings in the time arithmetic.** `hr`, `hms+`, `hms-` and
  `hms>str` take a time string `"HH:MM"` or `"HH:MM:SS"` wherever they
  take an H.MMSS number, so what `now`, `sunrise`, `sunset`, `dawn` and
  `dusk` leave on the stack goes straight in: `today alexandria dusk hr`
  is this evening's dusk in decimal hours, `"17:55" "7:20" hms-` is 10.35,
  and sunset sunrise `hms-` is the length of the day. `hms` still takes
  decimal hours only and says where a string should go instead.
- `rate_text` in the salary module keeps its text provably inside the
  buffer (a `-Wformat-truncation` error with newer GCC).

## MM-41 2.5

- **Time in hours, minutes and seconds**, as the HP-41's Time module kept
  it: H.MMSS, the hours before the point, then two digits of minutes, two
  of seconds and any fraction (1.3045 is 1 h 30 min 45 s). The dates
  module gains `x hms` (decimal hours to H.MMSS, 1.5125 → 1.3045), `hr`
  (back; both elementwise on a matrix), `hms+` and `hms-` (7.30 1.45 hms+
  → 9.15; 17.15 8.30 hms- → 8.45), `hms>str` and `str>hms` (to and from
  the "HH:MM[:SS]" strings of `now`, `sunrise` and `sunset`, so the length
  of a day is `sunset str>hms sunrise str>hms hms-`), `time` (the clock in
  H.MMSS, to the second) and a stopwatch (`runsw stopsw rclsw clrsw`).
  The same words serve angles in degrees, minutes and seconds. `hr` carries
  minutes or seconds past 59 over, as the HP-41 does (1.60 → 2). `help time` and the
  manual's "Time in hours, minutes and seconds" explain the form.
- A command name may end in `+` or `-` (`hms+`, `hms-`): the lexer keeps
  the sign with the name when that spelling is a command, as it already
  did for `>` and `%`.

## MM-41 2.4

- **In the browser.** <https://micomrkaic.github.io/mm-41/> is the
  calculator on a web page: the same C program compiled to WebAssembly,
  with GSL, the decimals and every module, and the page in the place of the
  terminal. It keeps a history of lines (↑ ↓), completes with Tab from the
  calculator's own completion code, shows the plots in colour, and has a
  panel of examples to click. Saved words, registers, settings and files
  you add are kept in the browser's storage; nothing is sent anywhere. The
  tutor works there too.
- `make web` builds it (Emscripten; GSL is compiled for WebAssembly the
  first time, Readline is replaced by a ten-name shim), `make web-test`
  runs the golden files through the WebAssembly build -- they print what
  the native build prints, to the character -- and drives the page in a
  browser. `web/README.md` has the details and the few differences from
  the terminal (no compiled modules, no shell).
- The interactive session can be driven a line at a time
  (`include/session.h`); `repl()` is that around readline.
- Running out of memory is survivable in the browser as well: with the
  2 GB a page may use filled with matrices, the next command is abandoned
  with an error and `clst` makes room again.

## MM-41 2.3

- **Gross and net pay.** The finance module works out a payslip under the
  tax rules of the United States (federal) and Slovenia, for 2025 and
  2026. `"si" usetax 2000 net` is what is left of 2,000 gross a month
  (1310.30); `gross` goes the other way, to the cent; `tax`, `contrib`,
  `cost` (to the employer), `wedge`, `atr` and `mtr` (average and marginal
  rates) are the other answers, each elementwise on a matrix, so that
  `0 250 8000 rrange dup mtr plot` draws the marginal rate; `payslip`
  prints the whole calculation and `taxinfo` the schedule.
  - United States: the standard deduction and brackets of each filing
    status (`"mfj" filing`; `single mfj mfs hoh`), Social Security up to
    the wage base, Medicare and the Additional Medicare Tax, the Child Tax
    Credit with its refundable part and phase-out (`2 children`); the
    employer's side with FUTA. Not state taxes, itemized deductions or
    pre-tax benefits.
  - Slovenia: the contributions (23.10% with long-term care), the OZP,
    the general allowance and its increase for low pay, the allowances
    for children and other dependants (`2 children`, `1 dependants`), the
    advance payment of income tax by the monthly scale as FURS makes it;
    for the employer the 17.10% and the contributions due on the minimum
    base. Checked to the cent against two independent calculators.
  - Amounts are per month for Slovenia and per year for the United
    States; `permonth` and `peryear` change that. Everything is computed
    in decimals and rounded half-up to cents where payrolls round.
  - A schedule is a text file. `"si-2026" taxfile` writes the built-in one
    to `tax/` in the configuration directory, where an edited copy takes
    precedence: a changed rate does not need a new release. The built-in
    figures come from published summaries of the official sources; the
    files name them.
  - `x M btax` is the tax on x by any scale, M being rows of (from,
    rate %).
- The choice of schedule, filing status, children, dependants and period
  is kept in config.txt (`tax = ...`); `usetax si`, `filing mfj` and
  `taxfile si-2026` work as bare lines and TAB completes the names.

## MM-41 2.2.1

A robustness release: no new commands. The calculator was run through
random sessions, damaged files and failed allocations under the address
and undefined-behaviour sanitizers and valgrind, and what that found is
fixed. Nothing that worked gives a different answer.

- **Numbers used as counts, indices and sizes are checked.** A number
  typed where a whole number in some range is expected (`roll`, `pick`,
  `sto`, `rcl`, `setprec`, `seed`, `reshape`, `get_aij`, `set_aij`,
  `rrange`, `movavg`, `hist`, `dateplus`, `workdayplus`, `int2str`, the
  random draws, the loop counters of programs, ...) was converted to an
  integer before it was looked at: `nan`, `inf`, `1e300` or a negative
  number then became a wild index or a request for 16 exabytes. About
  forty commands crashed or ran into undefined behaviour this way; all of
  them now report an error and leave the stack alone.
- **Matrices have at least one row and one column**, and no more than 16
  million cells from a literal: `[-1 2 $ 1 2]` and `[0 0 $]` are errors,
  not crashes.
- **Nothing hangs on a large argument.** Angles and hours are reduced with
  `fmod` instead of a loop that never ended for `1e300`; `ncr` and `npr`
  use the log-gamma function beyond 10000 terms; `sunrise` and its family
  check latitude, longitude and the UTC offset; `apv` stops when nobody is
  left alive.
- **`yield` and `xyield` are faster**: a bracketing solver (false position
  with the Illinois correction) replaces a dense scan. The answers are the
  same; a bond with no yield is reported in 0.7 s instead of 14 s.
- **Files are not trusted.** A truncated or damaged `registers.txt` loads
  what can be read and says how many lines were skipped, where it used to
  crash; a damaged saved stack leaves the stack you have (it used to be
  cleared first, and could free the same matrix twice). A complex matrix
  in a register is now written with the newline it lacked.
- **Running out of memory abandons the command, not the session.** A
  failed allocation inside any command -- GSL's included -- now ends that
  command with `out of memory: 'svd' was abandoned` and the stack as it
  was. Before, about half of the matrix commands crashed. The stack is
  restored after an error by moving the saved copy back, which needs no
  memory; and when there is no room even to save the stack before a
  command, the calculator says so and runs it anyway, so that a full
  machine can still be emptied with `drop` or `clst`.
- **Tests.** `tests/fuzz.py` (`make fuzz`) writes random sessions from the
  command table and damages the files the calculator reads;
  `tests/nomem.py` (`make nomem`) runs every command's example with its
  allocations failed one at a time; `tests/golden/robust.rpn` keeps the
  inputs that used to crash. The sanitizer build now also traps
  floating-point conversions that do not fit
  (`-fsanitize=float-cast-overflow`). CI runs all of it.

## MM-41 2.2

- **The tutorial.** `tutor` opens a book of fifteen short chapters you type
  along with, in the manner of vimtutor: each step shows a passage and a
  line to type; type it (or anything you like) and when the stack shows
  what the lesson expects the tutor says ok and moves on. `skip`, `back`,
  `again`, `retry` (the stack as the step found it), `q` leaves the tutor;
  progress is kept in config.txt so `tutor` resumes; `tutor 7` or `tutor
  finance` opens a chapter, `tutor list` shows them, `tutor reset` starts
  over; TAB completes the chapter names. The prompt shows the position
  (`tutor 3.2>>`).
- **`examples`.** The same book as a cookbook: `examples 7` prints a chapter
  with every line and its result, `examples all` the whole book.
- The book is `doc/tutor.txt`, compiled into the binary (`MM41_TUTOR=file`
  reads another); `= Title`, `> line`, `? expectation` are its whole
  format. `mm41 --tutor-check` runs every line against a fresh stack and
  checks every expectation; `make test` runs it, so the book cannot drift
  from the program.

## MM-41 2.1.1

- **Help with your own words.** `help` for every command that takes an
  execution token (`integrate romberg fzero solve minimize deriv fsum fprod
  exec`, `odeint odesol`, `sims`, `fplot`) now says what the word it is
  given must do (`x -- f(x)`, `t y -- y'`, `-- x`) and shows an example
  with a word of your own, plus how to handle a function with a parameter:
  fix it inside the word (`: j2 2 besselj ;` then `0 10 @j2 integrate`) or
  keep it in a register (`: jn 0 rcl besselj ;`). `help numerics` and the
  manual (Numerical methods, "Functions of your own") say the same at
  more length. The result of `integrate` is described as the integral, not
  a matrix.

## MM-41 2.1

- **Scripts.** `mm41 script args...` runs a file given without an option
  (so `#!/usr/bin/env mm41` makes a script a program), pushing the
  arguments first -- numbers as numbers, the rest as strings -- and prints
  nothing but what the script prints with the new word `.` (the top of the
  stack plainly, dropped: a number as a number, a string without quotes, a
  matrix as rows). `-` reads the script from stdin. `-q` suppresses the
  final stack, `-p` prints the top plainly at the end, `-x` stops at the
  first error. `n exit` ends a run with that status, `"NAME" env` reads an
  environment variable. Lines starting with `#` are comments in batch
  input. Exit status 0; 1 if any error was reported or what `exit` said; 2
  for a usage error or a file that cannot be opened.
- `tests/run_scripts.sh` (14 cases) runs under `make test`.

## MM-41 2.0

- **plot** module (25 words): graphs in the terminal, two pixels to a cell
  in quadrant blocks, round-number ticks, labelled axes, a legend, colour
  on a terminal. `x y plot`, `scatter`, `steps`, `x h bars`, `v k hplot`,
  `M mplot` (odeint, lorenzm, lifetab, km output as it is), `a b @f fplot`
  (failures leave gaps); `hold` overlays up to eight series, `show`
  redraws; `ptitle pxlabel pylabel plegend`, `pxlog pylog plin`, `pgrid`,
  `pxrange pyrange pauto`, `psize`; `"fig.svg" psvg` writes the figure as
  vector graphics (640 x 400, every series, legend, labels, log axes) for
  a document, `ptxt` the text.
- Fixed: a `bool` declared after `decimal.h` in a module was an `int`,
  because decNumber's header redefines `_Bool` unless HAVE_STDBOOL_H is set;
  it is now set for every compilation unit (ASan found it as a 4-byte read
  of a 1-byte global).
- Manual chapter Graphs with figures; `help plot`; README, MANUAL.md, man
  page; golden plot.rpn.

## MM-41 1.9

- **The manual at the prompt.** `manual` opens the user manual in the pager
  (`$PAGER`, then less, then more); `manual survival`, `manual 9.3` or
  `manual npv` opens it at that chapter, section or first mention, with
  `n` for the next match and `q` back to the prompt; TAB after `manual`
  completes the chapter titles. In a pipeline the chapter is printed. The
  text is `doc/mm41-manual.txt`, rendered from the LaTeX by `make docs`
  with pandoc (`doc/manual-text.lua` numbers the headings), committed, and
  installed next to the PDF; `$MM41_MANUAL` overrides where to look.

## MM-41 1.8

- **Reading files.** `"table.txt" readmat` reads a table as it is: one row
  per line, numbers separated by spaces, tabs, commas or semicolons; blank
  lines, `#` `\` `//` comments and a non-numeric header are skipped, the
  first data row sets the column count. `readvec` takes every number in a
  file as one column, `"file" j readcol` one column of a table. `getcol`
  and `getrow` take one out of a matrix on the stack. (matrices 1.1)
- **Fitting published tables.** `x q lawfit` and `x l lawfitl` fit the
  current survival law to a life table's qx or lx by least squares on the
  log scale; a Gompertz-Makeham table is recovered exactly. `v incfits`
  fits the current income family to quintile or decile shares, `p L
  incfitl` to Lorenz-curve points, shape parameters only (the curve is
  scale-free); the 2019 US household quintiles give a Dagum Gini of 0.486
  against the published 0.484. (survival 1.1, income 1.1)
- Manual: Reading from files, Fitting a published life table, Fitting a
  published table of shares; help survival, help income; README, MANUAL.md,
  man page; goldens with data files under tests/golden/data.

## MM-41 1.7

- **survival** module (29 words). A lifetime law is selected once with its
  parameters, `"makeham" [a b c] setlaw` -- exponential, Weibull, Gompertz,
  Gompertz-Makeham, Siler, log-logistic, lognormal, gamma -- and every
  other word takes only the age: `surv haz cumhaz lifepdf lifecdf lifeinv`,
  `lifemean lifemed lifevar lifemode`, `elife` (expected remaining life),
  `curtate`, `tpx nqx px qx lx`, `lifetab` (age lx dx qx ex), the actuarial
  present values `ax axn Ax Axn`. From data: Kaplan-Meier `km`,
  `nelsonaalen`, the `logrank` test, and `lifefit` (maximum likelihood with
  right censoring, Nelder-Mead on the log-parameters).
- **income** module (36 words). A family is selected once, `"dagum" [a b p]
  setdist` -- Pareto, lognormal, Dagum, Singh-Maddala (Burr XII), Fisk,
  gamma, Weibull -- then `incpdf inccdf incq`, `incmean incvar incmed
  incmode`, `gini` (closed form), `theil mld atkinson`, `lorenz lorenzm
  share top deciles palma qratio`, `headcount povgap fgt`, `incfit`; and
  the same measures from a vector of incomes, `ginid theild mldd atkinsond
  lorenzd decilesd palmad topd headcountd povgapd fgtd`.
- Matrix literals without the header: `[1 2 3]` is a row vector, `[1 2; 3 4]`
  a 2 x 2 matrix. `[rows cols $ ...]` still works and is what the calculator
  writes. A token may now be 32 KB, so a long vector can be pasted.
- Manual chapters Survival analysis and Income distribution; `help survival`,
  `help income`; README, MANUAL.md, man page; goldens survival.rpn and
  income.rpn, every new word type-swept under ASan, values checked against
  independent integration and scipy.

## MM-41 1.6

- **Skins.** `skin hp41`, `skin hp12c`, `skin hp48` (or `"hp41" skin`) draw
  the stack listing the way that calculator's display would have: one
  twelve-character LCD line per level with the 41C's annunciators and its
  FIX/SCI number format (ten-digit mantissa, `6.02 23`, `1.00-05`); a
  seven-segment display as pixel digits in half blocks, with BEGIN; the 48's screen
  with its `{ HOME }` line, level numbering and STD/FIX formats, at text
  size (`hp48`) or as a dot matrix in quadrant-block pixels (`hp48px`). Every level is drawn, the top framed. `skin plain`
  restores the listing. Only the listing changes; pm, help, tables and
  errors are untouched. Saved in config.txt; TAB completes the names.
- A new splash screen: the name as a dot-matrix wordmark in an LCD frame.
  One command that was listed is listed no more.
- `src/skins.c` is new; `print_stack` defers to it when a skin is on.
- Manual section Skins (with sample displays), README, MANUAL.md, man page,
  help and help syntax; golden display.rpn.

## MM-41 1.5

- **Growing annuities.** A sixth TVM register, `g%`, the growth of the
  payment from one period to the next: payment t is pmt·(1+g%/100)^(t−1),
  pmt being the first. `?pv ?pmt ?fv ?n ?i%` honour it, `?g%` solves for
  it, `tvm` shows it, `clrtvm` resets it to 0 (the HP-12C level annuity).
  The annuity factor becomes ((1+r)^n − (1+g)^n)/(r − g), with the limits
  n(1+r)^(n−1) at r = g and n at r = g = 0. `?n` stays a closed form when
  fv = 0 (the level-annuity formula at the growth-adjusted rate
  (1+i)/(1+g) − 1); with both g and fv non-zero there are two exponentials
  in n and it is bracketed over 0..10000 periods and bisected, like `?i%`. `amort`/`amortm` grow the payment column, so a graduated-payment
  schedule is `g%` and `amort`.
- The amortisation schedule's final balance no longer shows a 1E-31 residue
  of 34-digit arithmetic as `-1.0000e-31`; residues below 1E-20 of pv print
  as 0.
- Manual: Time value of money rewritten around the general equation, with
  indexed-pension, savings, break-even-growth and graduated-mortgage
  examples; `help finance`, README, MANUAL.md and the man page updated.

## MM-41 1.4.1

- Bare-name line forms. A line that is only `use`, `unuse`, `load`, `run`,
  `batch` or `usehol` and one unquoted name is read as the string form:
  `use const` is `"const" use`, `usehol us` is `"us" usehol`, `load
  hello.so` is `"hello.so" load`. Only that exact shape is rewritten; a
  quoted name, a second argument, or the command inside a word definition
  is evaluated as written. If the line fails, the stack is left untouched.
- TAB after `help ` completes modules, topics and categories as well as
  commands and words (`help st` offers `stat` and `strings` alongside `sto`).
- TAB after `use ` completes the word modules in the config directory, after
  `unuse ` the loaded ones, after `usehol ` the rule sets and calendar
  files, after `load `, `run ` and `batch ` file names.
- Documented in the manual (Entering data, "Line forms"), `help`, `help
  syntax`, `help modules`, README, MANUAL.md and the man page.

## MM-41 1.4

The HP-41 application pacs that were still missing, as modules.

- **stat** (built in): `mean sd sem median skew kurt`, `quantile`, `cov`,
  `corr`, `movavg`, `hist`; the Advantage Pac's curve fits `linfit expfit
  logfit powfit` (coefficients and R² as a row vector); multiple regression
  `ols` (intercept added) and `olstab` (coefficient, standard error, t, p,
  and R²); the t, chi-square, F, binomial and Poisson distributions
  (`tcdf tinv chi2cdf chi2inv fcdf finv binompdf binomcdf poispdf poiscdf`).
- **random** (built in): `seed`; one draw `rnorm runif rpois rexp`; n draws
  as a column `normrnd unifrnd poisrnd binomrnd exprnd trnd chi2rnd`;
  `resample` (bootstrap) and `shuffle`; `n @f sims` runs a word n times and
  collects what it leaves; `mcstats` summarises a vector.
- **ode** (built in): `y0 t0 t1 n @f odeint` and `y0 t0 t1 @f odesol`,
  adaptive RKF45 to `tol`; the word is `t y -- y'`, scalar or a system with
  y a row vector.
- **special**: `erf erfc gammap gammaq betainc digamma zeta besselj bessely
  besseli besselk airyai airybi ellk elle expint lambertw`, all through
  GSL's error-checked entry points.
- **const.mm**, a second shipped word module: the physical and astronomical
  constants (CODATA 2018, SI).
- Cash flows: a matrix with two columns is always amount and repeat count,
  1×2 included, so `[1 2 $ 1000 100] 0 npv` is 100 000; two single flows are
  the column `[2 1 $ 1000 100]`. (1.1–1.3 read a 1×2 as two flows.)
- Fixed-point display falls back to scientific notation for a real it could
  only show as 0.000000 or as a fifteen-digit integer (`h` is
  `6.626070e-34`, not `0.000000`).
- `help stat`, `help ode`; the help legend knows vectors, regressors, degrees
  of freedom and the fit results.

## MM-41 1.3

- **`help name`**: one command in full. The stack picture is unfolded into
  the entries the command takes, each with what it must be (a date string
  or YYYYMMDD, a cash-flow vector, a rate in percent, a whole number, ...),
  what it leaves, and the example, which is run on a scratch stack when it
  has no side effects so the result is shown too. `help module` and
  `help category` list a module or a category, `help word` shows a user
  word, and `help text` searches names and descriptions (`help holiday`).
  `help` followed by a name is a line form: the name is looked up, not
  executed, and the stack is left alone. `"name" usage` shows the same page.
  Concept pages introduce one part of the calculator before its listing:
  `help modules` (the three kinds and how to add one), `help words`,
  `help decimal`, `help finance`, `help workdays`, `help numerics`,
  `help syntax`.
- Stack pictures write multi-word results as one token (`mod(y,x)`,
  `lnΓ(x)`, `[A;B]`, `[A|B]`).

## MM-41 1.2

- **Workdays and holiday calendars** in the dates module: `d1 d2 workdays`
  (both ends inclusive, negative when reversed: Excel's NETWORKDAYS),
  `date n workdayplus` (WORKDAY), `date isworkday`. The holiday calendar is
  a list of dates kept for the session: `"us" usehol` (the eleven federal
  holidays with the Saturday->Friday / Sunday->Monday observance rule),
  `"si" usehol` (Slovenia's work-free days, Easter Monday included), or
  `"name" usehol` from `~/.config/mm41/holidays/name.txt` (one date per
  line, comments allowed; `make install` ships an annotated `example.txt`).
  `usehol` records the name in `config.txt` (`holidays = us`) and the
  calendar is loaded on first use; `holidays` and `year name yholidays` push
  a calendar as a vector of YYYYMMDD, `H sethol` installs any vector, `hol`
  shows it, `clrhol` removes it. A calendar that cannot be loaded is an
  error on every use rather than a silently wrong count.
- The calendar core (serial days, Hinnant's civil/days algorithm, Easter,
  the two date spellings) moved from the finance module to `src/calendar.c`
  and is shared by the dates and finance modules.
- A matrix whose entries are all whole numbers prints them as integers
  (`pm`), so date vectors and cash-flow tables are readable; other matrices
  print as before.
- **Fixed:** `config.txt` was written as `key = value` but read with the
  space left in the key, so no setting (precision, display mode, number
  mode, tolerance) ever survived a restart. Keys and values are trimmed.

## MM-41 1.1

MM-B1, the decimal business calculator, becomes two modules; with this
release MM-41 contains the whole MM family.

- **Decimal numbers**, a fifth stack type (glyph `𝔻`): IBM decNumber,
  vendored under `vendor/decNumber/`, 34 significant digits, round-half-even.
  The literal suffix `d` makes a decimal and `b` a binary double; the
  `decimal`/`binary` commands switch the number mode (prompt `MM-41[dec]>>`,
  saved as `number_mode` in `config.txt`). Decimal absorbs binary: a decimal
  combined with a real gives a decimal, the real converted by its shortest
  round-trip form. `+ - * / ^ chs abs inv sqrt exp ln log intg frac mod % %t
  %chg`, the comparisons and logic, `sto`/`rcl`, `savestack`/`loadstack`,
  `int2str` and the control words accept decimals; the binary-only parts
  (trigonometry, complex, matrices, numerics) reject a decimal value with a
  message naming `>bin`, while a decimal given as an index, count, dimension,
  precision or flag is converted. Module `decimal`: `decimal binary >dec >bin
  round decmode isdec`. Fixed-point display rounds to `setprec` places,
  scientific display shows the number as stored.
- **Finance module** (`modules/finance/`), MM-B1's kernel ported onto the
  decimal type; every word computes and returns decimals, rates in percent
  per period, cash received positive. TVM registers `n i% pv pmt fv`, solvers
  `?n ?i% ?pv ?pmt ?fv` (closed forms; the rate by bracketing and decimal
  bisection), `beg`/`end`, `clrtvm`, `tvm`; `amort` (printed schedule) and
  `amortm` (n×4 matrix); `npv`/`irr` over cash-flow vectors in time order
  (N×2 for repeat counts); `nom>eff`, `eff>nom`; `sl`, `soyd`, `db`;
  `bprice`, `byield`; dated `xnpv`, `xirr` (actual/365 from the first date),
  `xprice`, `xyield`, `xaccr` (SIA conventions, bases 0–4), `yearfrac`;
  dates as `"d.m.yyyy"` strings or `YYYYMMDD` numbers, converted by
  `date>ymd`/`ymd>date`. The `tests/golden/finance.rpn` cases reproduce
  MM-B1's regression values (and Excel's PRICE/YIELD/ACCRINT/XNPV/XIRR
  examples).
- The `std` macros `npv` and `irr` (latest flow first, rate as a fraction)
  are removed in favour of the finance words.
- In decimal mode a decimal is accepted wherever a command wants an index,
  count, dimension, precision or flag (`2 setprec`, `1 pick`, `5 rcl`,
  `3 3 eye`, `do ... loop` limits, the numerical methods' bounds).
- Fixes from a type sweep of every command under ASan: a matrix pushed onto
  a full stack was leaked; `reshape` with huge dimensions overflowed an
  `int`; `eye`, `ones`, `zeroes`, `rand` and `randn` now refuse more than
  50 million elements instead of asking GSL for terabytes. `pop` clears the
  vacated slot so the leak detector sees what is really leaked.
- Manual chapters *Decimal numbers* and *Finance*; the *Coming from* appendix
  maps every MM-B1 word to its MM-41 spelling.

## MM-41 1.0

MM-41 unifies the MM calculator family. It starts from MM-15 2.1 (which
already contained MM-11 and MM-14) and restructures it into modules; every
MM-15 command, word and program runs unchanged.

- **Modules.** `include/module.h` defines a module as a named, versioned set
  of commands with init/shutdown hooks. The core (stack, types, words,
  errors, batch) is the module `core`; complex, special, matrices (with
  polynomials), numerics, strings, registers, dates and programs are modules
  under `modules/<name>/`, compiled in according to `MODULES` in the
  Makefile. `modules` and `--modules` list them; `"name" usage`, `listfcns`
  and the generated reference name the module of each command. Two modules
  defining one name is an error at load time.
- **Word modules.** Files of definitions (`name body` or `: name body ;`
  lines, optional `\ module name version summary` header) in
  `~/.config/mm41/modules/*.mm` are loaded at startup; `"name" use` and
  `"name" unuse` load and unload by hand; `listmacros` lists them by module.
  `predefined_macros.txt` is now the `std` word module, installed as
  `modules/std.mm`.
- **Compiled modules.** A shared object exporting `mm41_module()` is loaded
  with `"file.so" load` or from the same directory at startup;
  `make shared-module DIR=...` builds one; `examples/modules/hello/` is a
  complete example. `mm41` is linked with `-rdynamic` so a module uses the
  calculator's own API.
- Binary `mm41`, config in `~/.config/mm41/`, prompt `MM-41>>`, man page
  `mm41.1`, manual `doc/mm41-manual.pdf` with a Modules chapter.

The MM-15 history below is kept for reference.

## MM-15 2.1

- **User manual.** `doc/manual.tex` builds `doc/mm41-manual.pdf` (`make
  manual`, LuaLaTeX or XeLaTeX); the command reference appendix is generated
  from the dispatch table by `mm41 --commands-tex`. The PDF is in the
  repository and is installed with the docs. README and MANUAL.md rewritten;
  the help screen (`help`) rewritten; every command's help text revised so
  that stack pictures and descriptions match what the command does.
- **Argument orders and semantics made consistent** (each one was documented
  one way and implemented another):
  - `set_aij` takes `A i j x` (matrix deepest, like `get_aij`) and consumes
    `i j x`; a complex `x` promotes a real matrix.
  - `rrange` takes `start step end`; 1.x ignored two of its arguments.
  - `days2eoy` takes the date on the stack; 1.x ignored it and used today.
  - `eq`/`neq` compare strings.
  - Column and row reductions (`csum`, `cmean`, `cvar`, `cmin`, `cmax` and the
    `r` variants) consume the matrix; 1.x left it underneath. The `cond`,
    `norm2`, `normfro` and `irr` macros no longer leave debris on the stack.
  - `A x ^` with a non-integer `x` is an error; 1.x silently truncated the
    exponent and returned the identity for `A 0.5 ^`.
  - `intg`/`frac` documented as HP truncation toward zero (unchanged).
  - `gravity` is 9.80665.
- **Real and complex matrices mix** in `+ - * .* ./ .^` and with complex
  scalars; the real operand is promoted.
- `print` prints a matrix in full; complex literals may contain spaces,
  `( 1 , 2 )`; `[2, 2, "file"]` may contain spaces and reports a missing file
  instead of pushing a null matrix.
- Programs: comment lines are skipped, the listing is printed only in verbose
  mode, and the never-settable `ctr_*?` tests are gone.
- Word definitions are not echoed in batch mode (unless `verbose_mode = 1`).
- `npv` macro simplified to `cashflows rate npv`. `make install` now
  replaces `~/.config/mm41/predefined_macros.txt` with the shipped file, so
  the macros always match the program; `config.txt` and `user_words.txt` are
  still left alone. Keep your own macros in `user_words.txt` (or in a file you
  `loadwords`), not in the macro file.
- `errors.c` builds with gcc 14's `-Wformat-overflow`.
- GSL 2.8 reports a singular matrix from the LU decomposition itself; `minv`
  now says "singular" and `det` returns 0 with any GSL version. Negative
  zero prints as 0.

## MM-15 2.0

Six commits on top of 1.1, each buildable and tested on its own.

### Behaviour you will notice

- **Atomic errors.** Every top-level token snapshots the stack; on error
  the stack is restored, the message goes to stderr, and the rest of the
  line is skipped. A user word is one token. Nothing silently pushes `0`,
  `inf` or a half-result any more; `fzero` no longer "pushes a back".
- **One promotion rule.** `sqrt`, `ln`, `log`, `asin`, `acos`, `acosh`,
  `atanh` and `^` promote a real argument outside the real domain to a
  complex result, and a real matrix with one such entry to a complex
  matrix. Previously `-1 sqrt` promoted but `-8 3 inv ^` gave `nan`.
  Division by zero is an error.
- **`sto` takes `value n sto`** (HP order; 1.x took `n value sto`). The
  `sto_add`/`sto_sub`/`sto_mul`/`sto_div` macros are updated.
- **`substr` takes `s start end substr`** (the string deepest, 0-based,
  end exclusive), matching its own help; 1.x wanted the string on top.
- **`roll` takes its depth from the stack** (`1 roll` = swap, `2 roll` =
  rot); 1.x ignored the argument and always rolled depth 2. `pick` and
  `depth` are new.
- **Numerical methods take `@name`** execution tokens instead of a word
  selected by index with `selword`: `0 pi @sin integrate`,
  `a b @f fzero`. `set_intg_tol`/`set_f0_tol` are replaced by one `tol`.
- **Batch mode.** `-e EXPR`, `-f FILE`, or stdin that is not a terminal:
  no splash, no per-line echo, final stack printed, exit status 1 on any
  error. `-n` skips the saved macros/words/config. `--commands` prints the
  command reference; `--version`.
- **Startup** no longer runs `curl` (1.1), reads config from
  `$XDG_CONFIG_HOME`/`$HOME` at run time (1.1), is silent on a missing
  config/macro file, and autoloads `user_words.txt`.
- **`roots` takes coefficients highest degree first**, like `pval` and
  Matlab. 1.x passed them to GSL in ascending order while `pval` used
  descending, so `[1 3 $ 1 -3 2] roots` gave 0.5 and 1 instead of 1 and 2.
  `pval` accepts a column vector and a complex x; both check their arguments.
- **Wrong argument types are errors, not crashes or leaks.** `join_v`,
  `join_h` and `pinv` segfaulted on a non-matrix; `det`, `eig`, `pval`,
  `roots`, `split_mat`, `cumsum_*`, `join_*`, `dow`, `dateplus`, `ddays`,
  `edmy` and the comparisons leaked their arguments on every call, and some
  thirty commands leaked the argument on a type error. A sweep of all
  built-ins over every combination of argument types, and a random fuzz, now
  run clean under ASan with leak detection.

### Words

- Compiled at definition time: unknown names are rejected immediately,
  control flow becomes branches. `if/else/then`, `begin/until`,
  `begin/while/repeat`, `do/loop/+loop` with `i`/`j` work inside words.
- Redefinition replaces the word; callers see the new body.
- Runaway recursion stops at 256 levels with an error (1.x crashed).
- Names are validated (no built-ins, no control words, no leading digit);
  tables grow dynamically; bodies are unbounded.
- Macros and words share one implementation; both files load in two passes
  (forward references work) and report the line of anything that fails.
- `\` and `#` start comments.

### Numerics (ported from MM-14 2.0, cross-checked against SciPy)

`integrate` (tanh-sinh with adaptive bisection; endpoint singularities at 0
exact), `romberg`, `fzero` (Brent), `solve` (one guess), `minimize`
(Brent), `deriv` (Ridders), `fsum`, `fprod`, `exec`, `tol`, `nevals`,
`interr`. 62 cases against SciPy: worst relative error 3.5e-11.

### Structure

- `src/ops.c` is the one dispatch table: name, minimum depth, function,
  category, stack picture, help, example. Dispatch, the depth check,
  `usage`, `listfcns`, tab completion and `COMMANDS.md` come from it. The
  250-line `strcmp` chain, `function_list.c` and `help.c`'s table are gone.
- `errors.c`: `mm_error()` replaces ~470 `fprintf(stderr)`/`perror` sites
  and counts errors; that count drives rollback and the exit status.
- `numerics.c` replaces `integration_and_zeros.c`.
- New built-ins: `conj` (was listed but not implemented), `pow` alias,
  `%`, `%t`, `%chg`, `mod`, `fact`, `ncr`, `npr`, `pick`, `depth`.
  Removed: the never-dispatched lowercase `goto/xeq/lbl/ctr_*/top_*?`
  names (programs use `LBL/GOTO/GOSUB/RTN/END` in files), `selword`,
  `set_intg_tol`, `set_f0_tol`.
- Tests: `tests/run_golden.sh` with `tests/golden/*.rpn` (full stdout +
  stderr + exit status) next to the existing `.t` cases; both run under
  ASan in `make test`. `make golden` regenerates the `.out` files.
- Repo: `README.html`, `README_MM-41.html`, `camel_2_snake.py`,
  `data/bbb`, LaTeX aux files, `.rpn_history` and editor files removed;
  `MANUAL.md` points at the generated `COMMANDS.md`; man page `mm41.1`;
  `make install` installs the man page and docs, `make uninstall` removes
  them.

## MM-15 1.1

- `5 sto` read past the stack (ASan abort); fixed.
- A self-calling word overflowed the C stack; nesting now stops at 256.
- Config paths resolved at run time instead of `-DHOME_DIR` at compile time.
- Startup no longer runs `curl` against ipify/ip-api/wttr.in.
