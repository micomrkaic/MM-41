# MM-41 quick reference

The full manual is [doc/mm41-manual.pdf](doc/mm41-manual.pdf) (also installed
under `share/doc/mm41`). This page is the one-screen version; the complete
command list with stack pictures is [COMMANDS.md](COMMANDS.md).

## Input

| | |
|---|---|
| numbers | `3` `-1.25` `.5` `1e3`; `0.1d` decimal (34 digits), `2b` binary; `decimal`/`binary` set the mode |
| complex | `(1,2)` `(-1.2e-4, 0.7e2)` |
| strings | `"text"` with `\"` `\\` `\n` `\t` |
| matrices | `[1 2 3]` row vector, `[1 2; 3 4]` (`;` ends a row), `[rows cols $ a11 a12 ...]` row-major; `"file" readmat` / `readvec` / `"file" j readcol`, or `[2, 2, "file.txt"]` |
| comments | `\` or `#` to end of line |
| execution token | `@name` — a reference to a command or word, for the numerical methods |
| shell | `!command` pushes the command's output as a string |

All input is case sensitive. The stack is printed after every line:
`[0]` is the bottom, the highest index is the top. `undo` restores the stack
before the previous line; `q` quits.

## Stack

`dup drop swap over nip tuck` · `n pick` (copy depth n) · `n roll` (move depth
n to top; `1 roll` = swap, `2 roll` = rot) · `depth` · `clst` · `print ps pm` ·
`setprec` · `sfs` (fixed ↔ scientific) · `labels` (results by name in the listing after a line: `x y ttest2` shows `tstat:` `df:` `p:`; prompt only, one listing; on by default) · `skin plain|hp41|hp12c|hp48|hp48px` (draw the stack as that calculator's display; saved in config) · `savestack loadstack`

## Arithmetic and functions

`+ - * / ^` on reals, complex and matrices (`*` is the matrix product, `A B /`
is `A B⁻¹`, `A n ^` an integer matrix power); `.* ./ .^` elementwise.
`chs inv abs sqrt intg frac mod fact ncr npr` · `% %t %chg` (HP, keep y) ·
`exp ln log` · `sin cos tan asin acos atan sinh cosh tanh asinh acosh atanh` ·
`re im arg conj re2c split_c j2r` · `npdf ncdf nquant gamma ln_gamma beta ln_beta` ·
`erf erfc` · `a x gammap|gammaq` · `a b x betainc` · `digamma zeta` · `x n besselj|bessely|besseli|besselk` ·
`airyai airybi` · `k ellk|elle` · `expint lambertw` · constants (`const.mm`): `c h hbar G kB qe NA Rgas eps0 mu0 me mp mn amu alpha a0 muB sigmaSB Ryd eV atm g0 au ly pc Msun Rsun Mearth Rearth` ·
`pi e gravity inf nan` · `eq neq lt leq gt geq and or not` (flags 0/1).

Promotion: `-1 sqrt` → `(0,1)`, `2 asin`, `0.5 acosh`, `2 atanh`, `-1 ln`,
`-8 3 inv ^` all return complex. Division by zero is an error. Unary
functions apply elementwise to matrices.

## Decimals

Decimal absorbs binary: `0.1d 0.2 +` is exactly `0.3`. Arithmetic, `% %t
%chg mod`, `sqrt exp ln log intg frac`, comparisons, registers and control
words take decimals; trig, complex, matrices and numerics want `>bin` first
(a decimal used as an index, count, dimension, precision or flag is
converted). `>dec` · `>bin` · `x n round` (half-even) · `isdec` · `decmode`.
Fixed display rounds to `setprec` places; `sfs` shows a decimal as stored.

## Finance (all decimal; rates in percent per period; cash received +)

TVM: `n i% pv pmt fv g%` store (`g%`: growth of the payment per period, payment t = pmt·(1+g)^(t−1)) · `?n ?i% ?pv ?pmt ?fv ?g%` solve · `beg end` ·
`clrtvm tvm` · `amort` (prints) · `amortm` (n×4 matrix).
`cf rate npv` · `cf irr` — `cf` a vector in time order or N×2 amount/count.
`nom m nom>eff` · `eff m eff>nom` · `cost salvage life sl` · `… year soyd` ·
`… year factor db` · `cpn yld n redeem bprice` · `price cpn n redeem byield`.
Dated (dates `"d.m.yyyy"` or `YYYYMMDD`; `date>ymd ymd>date`): `M rate xnpv`,
`M xirr` (M = N×2 amount, date) · `settle maturity cpn yld redeem freq basis
xprice` · `… cpn price redeem freq basis xyield` · `settle maturity cpn freq
basis xaccr` · `d1 d2 basis yearfrac` (0 30/360, 1 act/act, 2 act/360,
3 act/365, 4 30E/360).

```
clrtvm 12 n 1 i% 10000 pv 0 fv ?pmt          \ -888.49
clrtvm 25 n 4 i% 2 g% -30000 pmt 0 fv ?pv    \ 576871.69  25 years of 30000 indexed at 2%
[6 1 $ -1000 300 300 300 300 300] 10 npv      \ 137.24
20080215 20171115 5.75 6.5 100 2 0 xprice     \ 94.6344
```

## Gross and net pay (finance; decimal, to the cent)

`"us" usetax` (United States, federal) or `"si" usetax` (Slovenia) selects the
schedule of the newest year built in, `"us-2025" usetax` a given one; the
choice is kept in config.txt. Amounts are per year for the US and per month
for Slovenia: `permonth peryear`. Circumstances: `"single" filing` (`mfj mfs
hoh`), `n children`, `n dependants`.
`gross net` · `net gross` (the inverse) · `gross tax` · `gross contrib` ·
`gross cost` (to the employer) · `gross wedge` · `gross atr` · `gross mtr`
(percent) — all elementwise on a real matrix · `gross payslip` (prints) ·
`taxinfo` · `"si-2026" taxfile` (writes the schedule to `tax/` in the
configuration directory to be edited) · `clrtax` · `x M btax` (tax on x by
any scale, M rows of from, rate%).

```
"si" usetax 2000 net                 \ 1310.30   of 2,000 gross a month
1500 gross                           \ 2333.35   the gross pay for 1,500 net
2000 wedge                           \ 44.05     percent of the employer's cost
"us" usetax "mfj" filing 2 children 90000 net     \ 81075.00
0 5000 200000 rrange dup mtr plot    \ the marginal rate against pay
```

## Matrices

`eye ones zeroes rand randn` · `start step end rrange` · `tran '` · `minv pinv
det eig chol svd kron` · `dim` · `A i j get_aij` · `A i j x set_aij` (0-based) ·
`reshape split_mat diag to_diag join_v join_h` · `csum rsum cmean rmean cvar
rvar cmin rmin cmax rmax` (c = per column → row vector; r = per row → column
vector) · `cumsum_r cumsum_c` · `roots pval` (coefficients highest degree first).

## Strings, registers, dates

`scon` · `s start end substr` · `s sub spos` (from 0; −1 if absent) · `s old new srep` · `strim` ·
`s2u s2l slen srev` · `n chr` · `s asc` (Unicode code points) · `x int2str` · `x num2str` (as displayed) ·
`x n fix2str` (n decimals) · `s str2num` · `"1 2 +" eval`.
`x n sto` · `n rcl` (registers 0–999, any type) · named registers: `x "rate" sto` · `"rate" rcl` (a letter, then letters, digits, `_` and `.`; Tab completes after the quote) · `reg clreg` · `pr ffr saveregs loadregs clregs`.
`view` — the top of the stack in full, a matrix as a table with rows and columns
numbered from 0, paged when larger than the screen (less scrolls sideways) ·
`view regs` · `view regs loan.` (the named registers that begin so) · `view words`. `edit` — the matrix on top in `$VISUAL`/`$EDITOR`
as a text table (or in the prompt's own form, `[1 2; 3 4]`), read back on save and quit (`undo` restores; a text that
cannot be read changes nothing and is kept) · `edit new` · `edit regs` ·
`edit words` · `edit <name>`.
Dates are `"d.m.yyyy"`: `today now dateplus ddays dow edmy num2date days2eoy
tz_offset` · `date lat lon zone sunrise|sunset|dawn|dusk` (zone: IANA name or
UTC offset). Times in H.MMSS as on the HP-41 (1.3045 = 1 h 30 min 45 s):
`x hms` · `h.mmss hr` · `a b hms+` · `a b hms-` · `hms>str` · `"HH:MM[:SS]"
str>hms` · `time` · stopwatch `runsw stopsw rclsw clrsw`; `7.30 1.45 hms+` →
9.15, `7.30 hr 3 * hms` → 22.30. A time string may stand for an H.MMSS
number: `"17:55" hr` → 17.916667, `sunset sunrise hms-` is the length of the day. Workdays (dates as `"d.m.yyyy"` or `YYYYMMDD`): `d1 d2 workdays`
(inclusive, NETWORKDAYS) · `date n workdayplus` (WORKDAY) · `date isworkday` ·
calendars `"us" usehol` / `"si" usehol` (built-in rules, saved in config) or
`"name" usehol` from `~/.config/mm41/holidays/name.txt` · `"us" holidays`,
`2027 "si" yholidays` (vectors) · `H sethol` · `hol` · `clrhol`.

## Words

```
: sq dup * ;                      nothing but a comment after the ;
: fac dup 1 gt if dup 1 - fac * then ;
: sum 0 swap 1 + 1 do i + loop ;
: hyp  dup *        \ a definition may go over lines:
       swap dup *   \ it ends at the ; and is kept as written
       + sqrt ;
```
A line with `:` and no `;` opens a definition (prompt `...>`); an empty line
gives it up; in a script an unfinished one is an error.
Control words inside definitions: `flag if ... else ... then` ·
`begin ... flag until` · `begin ... flag while ... repeat` ·
`limit start do ... loop` / `n +loop` with `i`, `j`.
`listwords` · `help name` / `"name" usage` · `manual` / `manual <chapter or word>` (the user manual in the pager) · line forms: `help name`, and `use name` / `unuse` / `load` / `run` / `batch` / `usehol name` for `"name" use` etc. when typed alone on a line · `"name" delword` (or `n delword`) · `clrwords` · `savewords` /
`loadwords` (`user_words.txt`, loaded at startup) · `listmacros`.

## Modules

`modules` lists what is loaded. Word modules: `~/.config/mm41/modules/*.mm`
(loaded at startup), `"name" use` or just `use name` at the prompt, `"name" unuse`; a file of `name body` or
`: name body ;` lines with an optional `\ module name version summary` header.
Compiled modules: `"file.so" load`, or drop the `.so` into the same directory;
`make shared-module DIR=...` builds one from `examples/modules/hello`-style
source. `make MODULES="..."` chooses the built-in modules.

## Statistics (`stat`) and simulation (`random`)

Vectors (N×1 or 1×N): `mean sd sem median skew kurt` · `v p quantile` · `x y cov` ·
`x y corr` · `v n movavg` · `v k hist`. Fits `x y linfit|expfit|logfit|powfit --
[a,b,r2]`; `X y ols -- beta` (intercept added), `X y olstab -- M r2` (coef se t p);
`x y n polyfit -- coeffs` (highest power first, for `pval` and `roots`).
Tests leave statistic, degrees of freedom, two-sided p (p on top): `v mu ttest` ·
`x y ttest2` (Welch) · `x y ttest2eq` (pooled) · `x y ttestpair` · `M chi2test` (table of
counts) · `obs exp chi2gof` (expected scaled to the total) · `y g anova -- F df1 df2 p`
(g: the group of each value) · `y g anovatab` (prints) · `x y spearman` · `v rank`.
Distributions: `x df tcdf` `p df tinv` `x df chi2cdf` `p df chi2inv` `x df1 df2 fcdf`
`p df1 df2 finv` `k n p binompdf|binomcdf` `k mu poispdf|poiscdf`.
Random: `n seed` · `mu sigma rnorm` `a b runif` `mu rpois` `rate rexp` (one draw) ·
`n mu sigma normrnd` `n a b unifrnd` `n mu poisrnd` `n m p binomrnd` `n rate exprnd`
`n df trnd` `n df chi2rnd` (columns) · `v resample` `v shuffle` · `n @f sims -- v` ·
`v mcstats -- [mean,sd,q05,q50,q95]`.

## Great circles (`nav`) and bits (`bits`)

Places are `lat lon` in decimal degrees (a zone name after them is skipped, so the
`std` location words work): `p1 p2 gcdist -- km` · `p1 p2 gcbearing -- deg` ·
`p1 p2 f gcpoint -- lat lon` · `p1 deg km gcdest -- lat lon`. Sphere of radius
6371.0088 km (about ½ % against the ellipsoid). `alexandria kranj gcdist` → 7109.41.

Whole numbers as words of `wsize` bits (32; `n setwsize`, 1–53; negatives are two's
complement): `i j band|bor|bxor` · `i bnot` · `i n shl|shr|rol|ror` · `i k bit` ·
`i bitcount` · `i signed`. `0 bnot >hex` → "FFFFFFFF".

## Differential equations (`ode`)

`y0 t0 t1 n @f odeint -- M` (t and state per row, RKF45 to `tol`) · `y0 t0 t1 @f
odesol -- y`. The word is `t y -- y'`; for a system y is a row vector.

## The rest of the HP-41 Math Pac (`mathpac`)

Angles are radians: `30 d>r`, `x r>d` (a matrix elementwise); `98.12 hr d>r` for 98°12'.

Triangles — a 2×3 matrix, sides a b c over the opposite angles A B C:
`a b c sss` · `a C b sas` · `A c B asa` · `a B A saa` · `a b A ssa` (B acute) ·
`a b A ssa2` (B obtuse, when b sin A < a < b) · `tri triarea` · `tri trishow`.

Coordinates — `x y r>p -- r theta` · `r theta p>r -- x y` · a second set of axes,
selected once: `[x0 y0] theta setframe` · `[x0 y0 z0] [a b c] theta setframe3`
(turn about an axis, right-hand rule) · `pt toframe` · `pt fromframe` (a vector, or a
matrix with a point per row) · `frame`.

Fourier series — a_0/2 + Σ a_k cos 2πkt + b_k sin 2πkt, t in periods, sample j at
t = j/N: `v k fourier -- ser` (rows a_k b_k, k = 0..K ≤ N/2) · `ser fourpolar`
(amplitude, phase) · `ser t fourval` · `@f n fsample -- v` (the word is `t -- f(t)`).

Number bases 2–36 — `x base >base -- s` · `s base base> -- x` · `x >hex` · `s hex>`
(fractions too; whole numbers exact to 2^53).

## Survival analysis (`survival`)

`"law" [params] setlaw` once: `exponential [lambda]` `weibull [k lambda]` `gompertz [b c]`
`makeham [a b c]` `siler [a1 b1 a2 a3 b3]` `loglogistic [alpha beta]` `lognormal [mu sigma]`
`gamma [k theta]`; `law` shows it, `lawpar` leaves the vector. Then `t surv haz cumhaz
lifepdf lifecdf` · `p lifeinv` · `lifemean lifemed lifevar lifemode` · `t elife` (expected
remaining life) · `x curtate` · `x n tpx nqx` · `x px qx lx` · `x0 x1 lifetab -- M` (age lx
dx qx ex) · `x i ax` `x n i axn` (annuity-due of 1 a year) · `x i Ax` `x n i Axn` (insurance).
Data (times, event 1 / censored 0): `t e km -- M` · `t e nelsonaalen -- M` · `t1 e1 t2 e2
logrank -- chi2 p` · `t e lifefit -- v ll` (maximum likelihood; the estimates become current).
From a life table: `x q lawfit -- v rss` (ages, qx) · `x l lawfitl -- v rss` (ages, lx).

## Income distribution (`income`)

`"family" [params] setdist` once: `pareto [xm alpha]` `lognormal [mu sigma]` `dagum [a b p]`
`singhmaddala [a b q]` `fisk [a b]` `gamma [k theta]` `weibull [k lambda]`; `dist` shows it.
Then `x incpdf inccdf` · `p incq` · `incmean incvar incmed incmode` · `gini theil mld` ·
`eps atkinson` · `p lorenz` `n lorenzm` · `p1 p2 share` · `p top` · `deciles` · `palma` ·
`p1 p2 qratio` · `z headcount povgap` · `z alpha fgt` · `v incfit -- v2 ll`.
From data: `v ginid theild mldd` · `v eps atkinsond` · `v n lorenzd` · `v decilesd palmad` ·
`v p topd` · `v z headcountd povgapd` · `v z alpha fgtd`.
From published shares: `v incfits -- v2 rss` (quintile/decile shares) · `p L incfitl -- v rss` (Lorenz points).

## Graphs (`plot`)

`x y plot` (line) · `scatter` · `steps` · `x h bars` · `v k hplot` (histogram) · `M mplot` (columns
against the first) · `a b xt fplot` (a word over [a,b]) · `hold nohold` · `show` · `pclear` ·
`"s" ptitle pxlabel pylabel plegend` · `pxlog pylog plin` · `pgrid` · `a b pxrange pyrange` · `pauto` ·
`w h psize` · `"f.svg" psvg` (vector export) · `"f.txt" ptxt`.

## Scripts

`mm41 script.mm41 args...` runs the file (`#!/usr/bin/env mm41` works), pushes the
arguments first, prints nothing but what the script prints with `x .`; `mm41 -p -e "..."`
prints the top plainly; `-q` no final stack; `-x` stop at the first error; `-` reads the
script from stdin; `n exit` sets the status; `"NAME" env`. Exit status 0 / 1 (an error) / 2
(usage, file not found).

## The tutorial

`tutor` — sixteen chapters you type along with (a passage, a line to type,
`ok` when the stack matches; `skip back again retry`, `q` leaves, progress kept
in config.txt); `tutor 7`, `tutor finance`, `tutor list`, `tutor reset`.
`examples 7` prints a chapter as a cookbook with every result, `examples all`
the book. `mm41 --tutor-check` verifies every line of it, and `mm41 --audit-pictures` every command's stack picture against its example.

## Numerical methods

`a b @f integrate` · `a b @f romberg` · `a b @f fzero` · `g @f solve` ·
`a b @f minimize` · `x @f deriv` · `lo hi @f fsum` / `fprod` · `@f exec` ·
`x tol` · `nevals` · `interr`. The function takes x and must leave one real;
it is usually a word of your own, defined on its own line: `: f dup * 2 - ;`
then `0 3 @f fzero`. A parameter is fixed inside the word (`: j2 2 besselj ;`
then `0 10 @j2 integrate`) or kept in a register (`: jn 0 rcl besselj ;`).
`help integrate` (any command taking `@f`) shows an example with your own word.

## Programs and batch

`"file.prg" run` — one instruction per line: `LBL name`, `GOTO name`,
`GOSUB name`, `RTN`, `END`, and tests (`top_gt?`, `top_eq0?`, ...) that skip
the next line when false. `"file" batch` runs ordinary lines.

`mm41 -e EXPR` · `-f FILE` · stdin · `-n` (no saved state) · `--modules` ·
`--commands` · `--version`. Exit status 1 if any error occurred.

## Files

`$XDG_CONFIG_HOME/mm41/` (default `~/.config/mm41/`): `config.txt` (precision, display, number mode, holiday calendar, tolerance),
`modules/*.mm`, `modules/*.so`, `holidays/*.txt`, `user_words.txt`, `registers.txt`,
`stack_backup.dat`, `.rpn_history`.
