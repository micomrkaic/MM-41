#define _POSIX_C_SOURCE 200112L
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#include <sys/types.h>
#include <sys/sysctl.h>
#endif

#include "errors.h"
#include <stdbool.h>        // for true
#include <stdio.h>          // for printf, fprintf, NULL, stderr
#include <stdlib.h>         // for free, malloc, qsort
#include <string.h>         // for strcmp
#include "ops.h"            // for ops, find_op
#include "module.h"         // for module_of
#include "words.h"          // for find_word
#include "xt.h"             // for xt_of
#include "globals.h"        // for skip_stack_printing
#include "help.h"           // for HelpEntry, help_menu, list_all_functions
#include "stack.h"          // for (anonymous struct)::(anonymous), TYPE_STRING
#include "eval_fun.h"       // for evaluate_line (running examples)
#include "print_fun.h"      // for print_stack
#include "labels.h"         // for stack_picture
#include <strings.h>        // for strcasecmp

static void describe_op(int idx);

#define BOLD      "\033[1m"
#define ITALIC    "\033[3m"
#define UNDERLINE "\033[4m"
#define RESET     "\033[0m"

#define title(s) printf(BOLD s RESET "\n")
#define subtitle(s) printf(UNDERLINE s RESET "\n")

void help_menu(void) {
  printf("\n");
  title("MM-41 " MM41_VERSION " -- RPN calculator for real, complex and decimal scalars, strings and matrices");
  subtitle("Entering data");
  printf("    Numbers 3  -1.2e-4   decimal 0.1d   complex (1,2)   strings \"text\"   all input is case sensitive\n");
  printf("    Matrices [1 2 3] (a row), [1 2; 3 4] (rows end at ;), or [rows cols $ a11 a12 ...];  \"t.txt\" readmat readvec\n");
  printf("    Comments start with \\ or #.  undo restores the stack before the previous line.\n");
  subtitle("Stack");
  printf("    dup drop swap over nip tuck  n pick  n roll  depth  clst  ps  print  pm\n");
  printf("    view  (a matrix as a numbered table, paged)  view regs     edit  (in $EDITOR)  edit new|regs|words|<name>\n");
  printf("    n setprec  sfs  skin plain|hp41|hp12c|hp48|hp48px (draw the stack as that calculator's display)\n");
  printf("    labels   results by name in the listing after a line (x y ttest2 shows tstat: df: p:); on to start, labels toggles\n");
  printf("    manual  manual <chapter>  manual <word>     the user manual in the pager (n next match, q back)\n");
  printf("    tutor  (a tour you type along with; tutor <n>, tutor list)   examples <n>  (a chapter as a cookbook)\n");
  printf("    x .  (print plainly, for scripts)   n exit   \"NAME\" env     mm41 script args...   mm41 -p -e \"...\"\n");
  subtitle("Arithmetic and functions");
  printf("    + - * / ^  chs inv abs sqrt mod fact ncr npr  %% %%t %%chg   .* ./ .^ (elementwise)\n");
  printf("    exp ln log  sin cos tan asin acos atan  sinh cosh tanh asinh acosh atanh\n");
  printf("    re im arg conj re2c split_c j2r   npdf ncdf nquant gamma ln_gamma beta ln_beta\n");
  printf("    erf erfc gammap gammaq betainc digamma zeta besselj bessely besseli besselk airyai airybi ellk elle expint lambertw\n");
  printf("    Real arguments outside the real domain promote to complex: -1 sqrt is (0,1).\n");
  subtitle("Decimals (34 digits, half-even; decimal absorbs binary: 0.1d 0.2 + is 0.3)");
  printf("    decimal binary (number mode)  >dec >bin  x n round  isdec decmode\n");
  subtitle("Finance (all decimal; rates in percent per period; cash received +)");
  printf("    n i%% pv pmt fv  ?n ?i%% ?pv ?pmt ?fv  beg end clrtvm tvm  amort amortm   cf rate npv  cf irr\n");
  printf("    nom>eff eff>nom  sl soyd db  bprice byield   xnpv xirr xprice xyield xaccr yearfrac  date>ymd ymd>date\n");
  subtitle("Gross and net pay (\"us\" usetax or \"si\" usetax first; help salary)");
  printf("    gross net  net gross  gross tax contrib cost wedge atr mtr  gross payslip   \"mfj\" filing  n children  n dependants\n");
  printf("    permonth peryear  taxinfo  \"si-2026\" taxfile  clrtax   x M btax (any scale: rows of from, rate%%)\n");
  subtitle("Statistics, random draws, differential equations (vectors are N x 1 or 1 x N matrices)");
  printf("    v mean sd sem median skew kurt  v p quantile  x y cov corr  v n movavg  v k hist   x y linfit expfit logfit powfit\n");
  printf("    X y ols olstab   x y n polyfit   tcdf tinv chi2cdf chi2inv fcdf finv binompdf binomcdf poispdf poiscdf\n");
  printf("    v mu ttest  x y ttest2 ttest2eq ttestpair  M chi2test  obs exp chi2gof  y g anova anovatab  x y spearman  v rank\n");
  printf("    n seed  rnorm runif rpois rexp  n ... normrnd unifrnd poisrnd binomrnd exprnd trnd chi2rnd  resample shuffle  n @f sims  mcstats\n");
  printf("    y0 t0 t1 n @f odeint   y0 t0 t1 @f odesol      (the word is  t y -- y')\n");
  subtitle("The HP-41 Math Pac's triangles, frames and Fourier series (help mathpac; angles in radians, 30 d>r)");
  printf("    a b c sss (sas asa saa ssa ssa2) trishow triarea   [x0 y0] theta setframe  pt toframe fromframe  x y r>p  r theta p>r\n");
  printf("    v k fourier fourpolar  ser t fourval  @f n fsample   x base >base  \"ff\" hex>  deg d>r  rad r>d\n");
  subtitle("Places and bits (help nav, help bits)");
  printf("    lat1 lon1 lat2 lon2 gcdist gcbearing   alexandria kranj gcdist   place bearing km gcdest   place place frac gcpoint\n");
  printf("    i j band bor bxor  i bnot  i n shl shr rol ror  i k bit  bitcount signed   n setwsize  wsize   (32 bits to start)\n");
  subtitle("Survival and income (help survival, help income)");
  printf("    \"makeham\" [a b c] setlaw  then  t surv haz cumhaz lifepdf lifecdf  p lifeinv  lifemean lifemed lifemode  t elife\n");
  printf("    x n tpx nqx  x px qx lx  x0 x1 lifetab  x i ax Ax  x n i axn Axn   t e km nelsonaalen  t1 e1 t2 e2 logrank  t e lifefit\n");
  printf("    \"dagum\" [a b p] setdist  then  x incpdf inccdf  p incq  incmean incmed  gini theil mld  eps atkinson  p lorenz  p top\n");
  printf("    palma  p1 p2 qratio share  z headcount povgap  z a fgt  v incfit   from data: v ginid theild mldd  v eps atkinsond ...\n");
  printf("    x q lawfit  x l lawfitl (fit a life table)   v incfits (fit quintile or decile shares)   \"f.txt\" readvec readmat\n");
  subtitle("Graphs (help plot)");
  printf("    x y plot scatter steps   x h bars   v k hplot   M mplot   a b @f fplot   hold   show   pgrid pxlog pylog\n");
  printf("    \"t\" ptitle pxlabel pylabel   \"a,b\" plegend   a b pxrange pyrange   w h psize   \"fig.svg\" psvg\n");
  subtitle("Matrices");
  printf("    tran ' minv pinv det eig chol svd kron  eye ones zeroes rand randn rrange\n");
  printf("    dim reshape get_aij set_aij split_mat diag to_diag join_v join_h\n");
  printf("    csum rsum cmean rmean cvar rvar cmin rmin cmax rmax cumsum_r cumsum_c  roots pval\n");
  subtitle("Words (user-defined commands)");
  printf("    : name body ;     e.g.  : sq dup * ;     then  5 sq     (a longer one goes over lines, to its ;)\n");
  printf("    inside a word: if else then   begin until   begin while repeat   do loop +loop  i j\n");
  printf("    listwords  \"name\" usage  \"name\" delword  savewords  listmacros\n");
  subtitle("Modules");
  printf("    modules  \"name\" use  \"name\" unuse  \"file.so\" load     word modules: ~/.config/mm41/modules/*.mm\n");
  printf("             (at the prompt: use name, unuse name, load file.so, usehol name -- TAB completes the name,\n");
  printf("             and after help the modules, topics and categories too)\n");
  subtitle("Numerical methods (@name pushes a function token)");
  printf("    a b @f integrate   a b @f romberg   a b @f fzero   x @f solve   a b @f minimize\n");
  printf("    x @f deriv   lo hi @f fsum   lo hi @f fprod   @f exec   x tol   nevals  interr\n");
  subtitle("Registers, dates, strings, programs");
  printf("    x n sto  n rcl  (n 0-999)   x \"rate\" sto  \"rate\" rcl  (a named one)   clreg  pr  view regs  saveregs loadregs\n");
  printf("    today now dow dateplus ddays sunrise sunset ...\n");
  printf("    d1 d2 workdays   date n workdayplus   \"us\" usehol  (holiday calendars: us, si, or holidays/*.txt)\n");
  printf("    x hms  h.mmss hr  hms+ hms-  hms>str str>hms  time  (H.MMSS, as the HP-41)   runsw stopsw rclsw\n");
  printf("    scon substr spos srep strim s2u s2l slen srev  chr asc  int2str num2str fix2str str2num  eval\n");
  printf("    \"file\" run   \"file\" batch   !shell command\n");
  subtitle("More help");
  printf("    listfcns            every command by module and category, with stack pictures\n");
  printf("    modules             the loaded modules\n");
    printf("    help <name>         one command in full: what it takes, what it leaves, its example run;\n");
    printf("                        also help <module>, help <category>, help <text> (search), help help\n");
    printf("    help modules        what modules are and how to add one; also help words, decimal, finance,\n");
    printf("                        workdays, time, numerics, stat, ode, mathpac, nav, bits, syntax\n");
  printf("    man mm41, and the manual mm41-manual.pdf in the share/doc directory\n");
  printf("\n");
  skip_stack_printing = true;
}

void list_all_functions_sorted(void) {
  list_ops_by_category();
}

/* Public function: print "name" usage: ... */
void usage(const char *name) {
    if (!name || !*name) {
        mm_error("usage: expected non-empty word name\n");
        skip_stack_printing = true;
        return;
    }

    int idx = find_op(name);
    if (idx < 0) {
        user_word *w = find_word(name);
        if (w) { word_print(stdout, w, "", NULL); skip_stack_printing = true; return; }
        mm_error("No usage information available for \"%s\".\n", name);
        skip_stack_printing = true;
        return;
    }
    describe_op(idx);
    skip_stack_printing = true;
}

/*
 * RPN word: usage
 *
 * Stack effect (logical):  name -- 
 * where `name` is a TYPE_STRING containing the word name, e.g. "sin".
 *
 * Behavior:
 *   - Pops a string from the stack
 *   - Calls usage(name) to print `"name" usage: ...`
 *   - Frees the popped string
 *   - On error (wrong type / empty string), prints a message,
 *     restores the stack element, and returns 0.
 *
 * Return value:
 *   1 on success, 0 on error.
 */

int op_usage(Stack *stack)
{
    /* Need at least one item on the stack */
    GUARANTEE_STACK(stack, 1);

    stack_element e = pop(stack);

    if (e.type != TYPE_STRING) {
        /* Wrong type: restore element and complain */
        mm_error("usage: expected a string with a word name on the stack.\n");

        /* Push it back based on its type so we don't silently lose data */
        switch (e.type) {
        case TYPE_REAL:
            push_real(stack, e.real);
            break;
        case TYPE_COMPLEX:
            push_complex(stack, e.complex_val);
            break;
        case TYPE_STRING:
            /* not possible here, but keep for completeness */
            push_string(stack, e.string);
            break;
        case TYPE_MATRIX_REAL:
            push_matrix_real(stack, e.matrix_real);
            break;
        case TYPE_MATRIX_COMPLEX:
            push_matrix_complex(stack, e.matrix_complex);
            break;
        default:
            /* Unknown type: nothing we can safely do */
            break;
        }

        return 0;
    }

    /* We have a string with the word name */
    const char *name = e.string ? e.string : "";

    if (name[0] == '\0') {
        mm_error("usage: empty string is not a valid word name.\n");
        free(e.string);
        return 0;
    }

    /* Delegate to the help system */
    usage(name);

    /* The usage() function already sets skip_stack_printing,
       but it's harmless to enforce it here too if you want: */
    skip_stack_printing = true;

    /* We own the string memory, so free it after use */
    free(e.string);

    return 1;
}

/* ======================================================================
 * help <topic>: one command in full, a module, a category, a word, or a
 * search of names and descriptions.
 * ====================================================================== */

/* What the operand names in the stack pictures stand for. The pictures are
   terse by design ("cf rate -- x"); this table turns them into the "needed
   stack entries" line by line. Matching is exact on the token, after the
   outer quotes are stripped. */
typedef struct { const char *token; const char *meaning; } Legend;
static const Legend legend[] = {
  { "x",        "a number: real, or complex, decimal or matrix where allowed" },
  { "y",        "a number: real, or complex, decimal or matrix where allowed" },
  { "z",        "a real or complex number (a matrix is taken elementwise)" },
  { "a",        "a real number" },
  { "b",        "a real number" },
  { "n",        "a whole number (real or decimal)" },
  { "reg",      "a register: a whole number from 0 to 999, or a name in quotes" },
  { "k",        "a whole number" },
  { "m",        "a whole number" },
  { "i",        "a whole number" },
  { "j",        "a whole number" },
  { "p",        "a probability in [0, 1]" },
  { "rows",     "a whole number of rows" },
  { "cols",     "a whole number of columns" },
  { "step",     "a real number" },
  { "start",    "a real number" },
  { "end",      "a real number" },
  { "lo",       "a real number, the lower bound" },
  { "hi",       "a real number, the upper bound" },
  { "guess",    "a real number near the root" },
  { "flag",     "0 or 1 (any nonzero counts as true)" },
  { "A",        "a matrix (real or complex)" },
  { "B",        "a matrix (real or complex)" },
  { "M",        "a real matrix" },
  { "I",        "a matrix" },
  { "V",        "a matrix" },
  { "v",        "a vector: an N x 1 or 1 x N real matrix" },
  { "v2",       "a vector: an N x 1 or 1 x N real matrix" },
  { "X",        "a real matrix, one observation per row" },
  { "y0",       "the initial state: a real, or a row vector for a system" },
  { "t0",       "a real number, the start" },
  { "t1",       "a real number, the end" },
  { "df",       "degrees of freedom (positive)" },
  { "df1",      "degrees of freedom (positive)" },
  { "df2",      "degrees of freedom (positive)" },
  { "mu",       "a real number, the mean" },
  { "sigma",    "a real number >= 0, the standard deviation" },
  { "coeffs",   "polynomial coefficients as a row vector, highest power first" },
  { "[a,b,r2]", "a row vector: the two coefficients and R-squared" },
  { "[mean,sd,q05,q50,q95]", "a row vector: mean, standard deviation, 5th, 50th and 95th percentiles" },
  { "beta",     "a column vector of coefficients, the intercept first" },
  { "s",        "a string" },
  { "s1",       "a string" },
  { "s2",       "a string" },
  { "sub",      "a string" },
  { "name",     "a string with the name" },
  { "prefix",   "a string: the first characters of the names wanted" },
  { "file.so",  "a string with the path of a shared object" },
  { "xt",       "an execution token: @word or @command, for a word of your own as much as a built-in (help numerics)" },
  { "S",        "a real number, the sum" },
  { "P",        "a real number, the product" },
  { "f'(x)",    "a real number, the derivative" },
  { "date",     "a date string \"d.m.yyyy\"; the finance and workday words also take the number YYYYMMDD" },
  { "date2",    "a date string \"d.m.yyyy\"; the finance and workday words also take the number YYYYMMDD" },
  { "d1",       "a date: \"d.m.yyyy\" or YYYYMMDD" },
  { "d2",       "a date: \"d.m.yyyy\" or YYYYMMDD" },
  { "settle",   "the settlement date: \"d.m.yyyy\" or YYYYMMDD" },
  { "maturity", "the maturity date: \"d.m.yyyy\" or YYYYMMDD" },
  { "yyyymmdd", "a date as the whole number YYYYMMDD" },
  { "year",     "a whole number" },
  { "time",     "a time string \"HH:MM\"" },
  { "h.mmss",   "a time (or an angle) in H.MMSS: hours, then two digits of minutes, two of seconds and any fraction; or a time string \"HH:MM\"" },
  { "\"HH:MM:SS\"", "a time string" },
  { "\"HH:MM[:SS]\"", "a time string, the seconds optional" },
  { "hours",    "a real number of hours" },
  { "zone",     "an IANA time zone name such as \"Europe/Ljubljana\", or a UTC offset in hours" },
  { "lat",      "latitude in decimal degrees, north positive" },
  { "lon",      "longitude in decimal degrees, east positive" },
  { "H",        "a vector of dates YYYYMMDD" },
  { "cf",       "cash flows: a column vector in time order, the first at t = 0, or a matrix with two columns, amount and repeat count" },
  { "rate",     "an interest rate in percent (per period; per year for the dated words)" },
  { "yld",      "a yield in percent" },
  { "cpn",      "a coupon rate in percent" },
  { "nom",      "a nominal annual rate in percent" },
  { "eff",      "an effective annual rate in percent" },
  { "pv",       "an amount; cash received is positive, cash paid negative" },
  { "pmt",      "an amount; cash received is positive, cash paid negative" },
  { "fv",       "an amount; cash received is positive, cash paid negative" },
  { "price",    "a price per 100 of face value" },
  { "redeem",   "the redemption value per 100 of face value" },
  { "cost",     "an amount" },
  { "salvage",  "an amount" },
  { "life",     "a number of periods" },
  { "factor",   "the declining-balance factor (2 = double declining)" },
  { "freq",     "coupons per year: 1, 2, 3, 4, 6 or 12" },
  { "basis",    "day count: 0 30/360, 1 act/act, 2 act/360, 3 act/365, 4 30E/360" },
  { "accrued",  "accrued interest per 100 of face value" },
  { "c",        "a number" },
  { "tri",      "a triangle: a 2 x 3 real matrix, the sides a b c over the angles opposite them (radians)" },
  { "angA",     "the angle opposite side a, in radians (30 d>r for 30 degrees)" },
  { "angB",     "the angle opposite side b, in radians (30 d>r for 30 degrees)" },
  { "angC",     "the angle opposite side c, in radians (30 d>r for 30 degrees)" },
  { "area",     "a real number" },
  { "deg",      "an angle in degrees: a real number, or a real matrix taken elementwise" },
  { "rad",      "an angle in radians: a real number, or a real matrix taken elementwise" },
  { "theta",    "an angle in radians" },
  { "radius",   "a real number, the distance from the origin" },
  { "origin",   "where the frame's origin lies, as a vector: [x0 y0], or [x0 y0 z0] in space" },
  { "axis",     "the axis of rotation as a vector [a b c], of any length" },
  { "pt",       "a point in the original coordinates: a vector, or a matrix with a point in each row" },
  { "pt'",      "a point in the coordinates of the frame: a vector, or a matrix with a point in each row" },
  { "ser",      "a Fourier series: a real matrix with a row a_k b_k for each frequency k from 0" },
  { "pol",      "a Fourier series in polar form: a row of amplitude and phase for each frequency" },
  { "at",       "where to evaluate, in periods: a real number, or a real matrix taken elementwise" },
  { "base",     "a whole number from 2 to 36" },
  { "tstat",    "the t statistic" },
  { "Fstat",    "the F statistic" },
  { "chi2",     "the chi-square statistic" },
  { "obs",      "observed counts, as a vector" },
  { "expect",   "expected counts, proportions or weights, as a vector (scaled to the observed total)" },
  { "grp",      "a vector that says which group each value belongs to: equal numbers, one group" },
  { "rho",      "a correlation, from -1 to 1" },
  { "places",   "a whole number of bit positions" },
  { "lat1",     "latitude of the first place in decimal degrees, north positive" },
  { "lon1",     "longitude of the first place in decimal degrees, east positive (a zone name after it is skipped)" },
  { "lat2",     "latitude of the second place" },
  { "lon2",     "longitude of the second place (a zone name after it is skipped)" },
  { "km",       "a distance in kilometres" },
  { "bearing",  "a direction in degrees clockwise from north" },
  { "frac",     "a fraction of the way: 0 at the first place, 1 at the second" },
  { "...",      "any further items" },
};

static const char *legend_for(const char *tok) {
  char t[64];
  snprintf(t, sizeof t, "%s", tok);
  size_t n = strlen(t);
  if (n >= 2 && t[0] == '"' && t[n - 1] == '"') { t[n - 1] = '\0'; memmove(t, t + 1, n - 1); }
  for (size_t i = 0; i < sizeof legend / sizeof legend[0]; i++)
    if (strcmp(legend[i].token, t) == 0) return legend[i].meaning;
  return NULL;
}

/* Split "a b -- c d" into its two sides; tokens are whitespace separated. */
static int side_tokens(const char *side, char out[][64], int max) {
  int n = 0;
  const char *p = side;
  while (*p && n < max) {
    while (*p == ' ') p++;
    if (!*p) break;
    const char *q = p;
    while (*q && *q != ' ') q++;
    size_t len = (size_t)(q - p);
    if (len >= 64) len = 63;
    memcpy(out[n], p, len); out[n][len] = '\0';
    n++;
    p = q;
  }
  return n;
}

/* Every command that takes an execution token, with what the word it is
   given must do and an example that uses a word of your own. The results
   are fixed here rather than run: running one would define the word in the
   session. */
typedef struct { const char *name, *does, *example, *result, *param, *presult; } OwnWord;
static const OwnWord own_words[] = {
  { "integrate", "x -- f(x)",  ": f dup * 2 - ;   0 3 @f integrate",      "3   (x^2 - 2 over [0, 3])",  "0 10 @j2 integrate", "0.980066" },
  { "romberg",   "x -- f(x)",  ": f dup * 2 - ;   0 3 @f romberg",        "3",                          "0 10 @j2 romberg",   "0.980066" },
  { "fzero",     "x -- f(x)",  ": f dup * 2 - ;   0 3 @f fzero",          "1.414214",                   "4 7 @j2 fzero",      "5.135622   (the second zero of J2)" },
  { "solve",     "x -- f(x)",  ": f dup * 2 - ;   1 @f solve",            "1.414214",                   "5 @j2 solve",        "5.135622   (the zero of J2 near 5)" },
  { "minimize",  "x -- f(x)",  ": f 3 - dup * 1 + ;   0 5 @f minimize",   "3",                          "0 10 @j2 minimize",  "6.706131" },
  { "deriv",     "x -- f(x)",  ": f dup * 2 - ;   3 @f deriv",            "6",                          "10 @j2 deriv",       "-0.007453" },
  { "fsum",      "i -- f(i)",  ": f dup * inv ;   1 1000 @f fsum",        "1.643935",                   "1 20 @j2 fsum",      "0.851575" },
  { "fprod",     "i -- f(i)",  ": f 1 + ;   1 10 @f fprod",               "39916800   (11!)",           "1 5 @j2 fprod",      "0.000334" },
  { "fplot",     "x -- y",     ": f dup * 2 - ;   -2 2 @f fplot",         "the parabola, drawn",        "0 20 @j2 fplot",     "J2 over [0, 20], drawn" },
  { "exec",      "anything",   ": sq dup * ;   3 @sq exec",               "9",                          NULL, NULL },
  { "odeint",    "t y -- y'",  ": lg swap drop dup 1 swap - * ;   0.1 0 10 20 @lg odeint",  "21 rows of t, y for the logistic y' = y(1-y)", NULL, NULL },
  { "odesol",    "t y -- y'",  ": lg swap drop dup 1 swap - * ;   0.1 0 5 @lg odesol",      "0.942826   (the logistic curve at t = 5)",     NULL, NULL },
  { "sims",      "-- x",       ": coin 0 1 runif 0 round ;   1000 @coin sims mean",         "about 0.5   (the share of heads)",             NULL, NULL },
  { "fsample",   "t -- f(t)",  ": f 2 pi * * sin ;   @f 8 fsample 2 fourier",               "the series of one sine wave: b_1 = 1 and nothing else (t counts periods)", NULL, NULL },
};

static void describe_own_word(const Op *op) {
  const OwnWord *w = NULL;
  for (size_t i = 0; i < sizeof own_words / sizeof own_words[0]; i++)
    if (strcmp(own_words[i].name, op->name) == 0) { w = &own_words[i]; break; }
  printf("    with a word of your own (define it on its own line, then use @name):\n");
  if (w) {
    printf("      the word is  %s\n", w->does);
    printf("      %s\n", w->example);
    printf("      -> %s\n", w->result);
  }
  if (w && w->param) {
    printf("    a function with a parameter: fix the parameter inside the word (besselj is x n -- Jn(x); here n = 2)\n");
    printf("      : j2 2 besselj ;   %-22s -> %s\n", w->param, w->presult);
    printf("      2 0 sto   : jn 0 rcl besselj ;             the same with n in register 0; 3 0 sto changes it\n");
  } else {
    printf("    a parameter the word needs: fix it inside the word or keep it in a register (help numerics)\n");
  }
  printf("    a word from a word module or a built-in command works the same way: @sin, @npdf\n");
}

/* Examples with side effects on the session are shown but not run. */
static bool example_is_safe(const Op *op, const Module *m) {
  static const char *cats[] = { "Session", "Registers", "Programs", "Words", "Modules", "Display",
                                "Salary" };          /* every example there begins by choosing a tax schedule */
  static const char *names[] = { "n", "i%", "pv", "pmt", "fv", "?n", "?i%", "?pv", "?pmt", "?fv", "beg", "end",
                                 "clrtvm", "tvm", "amort", "amortm", "decimal", "binary", "setprec", "seed",
                                 "savestack", "loadstack", "eval", "exec", "run", "batch", "today", "now",
                                 "time", "runsw", "stopsw", "rclsw", "clrsw",
                                 "view", "viewregs", "viewgroup", "clreg", "edit", "editnew", "editwords", "editword", "editregs",
                                 "usehol", "sethol", "clrhol", "load", "use", "unuse",
                                 "setframe", "setframe3", "toframe", "fromframe", "frame",    /* would replace the frame in use */
                                 "setwsize",
                                 "psvg", "ptxt", "readmat", "readvec", "readcol",             /* a file that may not be there, or would be written */
                                 "hol" };                                                     /* the calendar, if one is installed */
  for (size_t i = 0; i < sizeof cats / sizeof cats[0]; i++) if (strcmp(op->cat, cats[i]) == 0) return false;
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) if (strcmp(op->name, names[i]) == 0) return false;
  if (m && strcmp(m->name, "programs") == 0) return false;
  if (strchr(op->example, '@')) return false;        /* needs a word the user may not have */
  if (!strncmp(op->example, ": ", 2)) return false;  /* would define a word in the session */
  return true;
}

/* Run the example on a scratch stack and show what it leaves. */
static void run_example(const Op *op) {
  Stack scratch;
  init_stack(&scratch);
  char line[512];
  snprintf(line, sizeof line, "%s", op->example);
  long before = error_count;
  bool quiet_was = errors_quiet;
  errors_quiet = true;
  evaluate_line(&scratch, line);
  errors_quiet = quiet_was;
  if (error_count == before) {
    if (scratch.top < 0) printf("    which leaves an empty stack\n");
    else { printf("    which leaves:"); print_stack(&scratch, NULL); }
  }
  free_stack(&scratch);
}

/* The audit runs in a process of its own, so an example may change the
   session as it likes; what it may not do is reach outside it (a file, the
   editor, the pager, another module) or need a word nobody defined. */
static bool audit_can_run(const Op *op, const Module *m) {
  static const char *cats[] = { "Session", "Words", "Modules" };
  static const char *names[] = { "eval", "exec", "run", "batch", "savestack", "loadstack", "saveregs", "loadregs",
                                 "view", "viewregs", "viewgroup", "edit", "editnew", "editwords", "editword", "editregs",
                                 "load", "use", "unuse", "usehol", "taxfile",
                                 "psvg", "ptxt", "readmat", "readvec", "readcol", "skin", "labels",
                                 "hol" };                                      /* the calendar, if one is installed */
  for (size_t i = 0; i < sizeof cats / sizeof cats[0]; i++) if (strcmp(op->cat, cats[i]) == 0) return false;
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) if (strcmp(op->name, names[i]) == 0) return false;
  if (m && strcmp(m->name, "programs") == 0) return false;
  if (!op->example || !op->example[0]) return false;
  if (!strncmp(op->example, ": ", 2)) return false;          /* two lines written as one: a word, then its use */
  for (const char *q = strchr(op->example, '@'); q; q = strchr(q + 1, '@')) {
    char word[MAX_WORD_NAME + 1];
    size_t n = 0;
    for (const char *c = q + 1; *c && *c != ' ' && n + 1 < sizeof word; c++) word[n++] = *c;
    word[n] = '\0';
    if (xt_of(word) < 0) return false;                       /* @f: a word the reader is to write */
  }
  return true;
}

/* --audit-pictures: is every stack picture true? The picture of a command
   is what help prints, and what the listing takes the names of results
   from (labels.h), so it should say what the command does. Each example
   that can be run is run on a scratch stack, the command itself last and
   apart: the stack must grow by the items the picture has on the right
   less those on the left. Returns the number of pictures that are wrong. */
int help_audit_pictures(void) {
  int checked = 0, wrong = 0, unrun = 0, open_pictures = 0, failed = 0;
  bool quiet_was = errors_quiet;
  for (int idx = 0; idx < n_ops; idx++) {
    const Op *op = &ops[idx];
    const Module *m = module_of(idx);
    char in[PICTURE_MAX][PICTURE_NAME], out[PICTURE_MAX][PICTURE_NAME];
    int n_in, n_out;
    bool open;
    if (!stack_picture(op->effect, in, &n_in, out, &n_out, &open)) {
      fprintf(stderr, "picture: %s has none (\"%s\")\n", op->name, op->effect ? op->effect : "");
      wrong++;
      continue;
    }
    if (open) { open_pictures++; continue; }
    /* the example up to the command, and the command: its last appearance
       as a word of the example, outside any string */
    const char *ex = op->example ? op->example : "";
    size_t ln = strlen(op->name);
    const char *at = NULL;
    bool in_string = false;
    for (const char *q = ex; *q; q++) {
      if (*q == '"') in_string = !in_string;
      if (in_string) continue;
      if ((q == ex || q[-1] == ' ') && strncmp(q, op->name, ln) == 0 && (q[ln] == ' ' || q[ln] == '\0')) at = q;
    }
    if (!at || !audit_can_run(op, m)) {
      if (getenv("MM41_AUDIT_LIST")) fprintf(stderr, "unchecked: %-12s [%s] %s\n", op->name, op->cat, ex);
      unrun++; continue;
    }
    char before[512];
    snprintf(before, sizeof before, "%.*s", (int)(at - ex), ex);
    char name[128];
    snprintf(name, sizeof name, "%s", op->name);
    Stack scratch;
    init_stack(&scratch);
    long errs = error_count;
    errors_quiet = true;
    evaluate_line(&scratch, before);
    int depth = scratch.top + 1;
    if (error_count == errs) evaluate_line(&scratch, name);
    errors_quiet = quiet_was;
    if (error_count != errs) {
      fprintf(stderr, "picture: %s: its example does not run (%s)\n", op->name, op->example);
      failed++;
    } else {
      checked++;
      int grew = scratch.top + 1 - depth;
      if (depth < n_in || grew != n_out - n_in) {
        fprintf(stderr, "picture: %s says \"%s\" (%d in, %d out), but \"%s\" took the stack from %d to %d item%s\n",
                op->name, op->effect, n_in, n_out, op->example, depth, scratch.top + 1, scratch.top == 0 ? "" : "s");
        wrong++;
      }
    }
    free_stack(&scratch);
  }
  fflush(stdout);
  fprintf(stderr, "pictures: %d checked, %d wrong, %d with an example that does not run; not checked: %d that reach outside the session or need a word of yours, %d of open size\n",
          checked, wrong, failed, unrun, open_pictures);
  return wrong + failed;
}

static void describe_op(int idx) {
  const Op *op = &ops[idx];
  const Module *m = module_of(idx);
  printf("\n" BOLD "%s" RESET "   %s   [module %s, %s]\n", op->name, op->effect, m ? m->name : "?", op->cat);
  if (op->help[0]) printf("    %s\n", op->help);

  char left[16][64], right[16][64];
  const char *dash = strstr(op->effect, "--");
  char ls[256] = "", rs[256] = "";
  if (dash) {
    snprintf(ls, sizeof ls, "%.*s", (int)(dash - op->effect), op->effect);
    snprintf(rs, sizeof rs, "%s", dash + 2);
  }
  int nl = side_tokens(ls, left, 16), nr = side_tokens(rs, right, 16);

  if (nl == 0) printf("    takes nothing from the stack\n");
  else {
    printf("    takes %d item%s (the last one named is on top):\n", nl, nl == 1 ? "" : "s");
    bool vectors = m && (!strcmp(m->name, "stat") || !strcmp(m->name, "random"));   /* x, y are data vectors there */
    for (int i = 0; i < nl; i++) {
      const char *lg = legend_for(left[i]);
      if (vectors && (!strcmp(left[i], "x") || !strcmp(left[i], "y"))) lg = "a data vector: an N x 1 or 1 x N real matrix";
      printf("      %-10s %s\n", left[i], lg ? lg : "");
    }
  }
  if (nr == 0) printf("    leaves nothing\n");
  else {
    printf("    leaves %d item%s:\n", nr, nr == 1 ? "" : "s");
    bool finance = m && strcmp(m->name, "finance") == 0;
    for (int i = 0; i < nr; i++) {
      const char *lg = legend_for(right[i]);
      if (strcmp(op->cat, "Numerics") == 0 && strcmp(right[i], "I") == 0) lg = "a real number, the integral";
      if (finance && !strcmp(op->cat, "Finance") && strcmp(right[i], "M") != 0 && strcmp(right[i], "date") != 0 && strcmp(right[i], "yyyymmdd") != 0)
        lg = "a decimal (the finance words always compute in decimals)";
      printf("      %-10s %s\n", right[i], lg ? lg : "");
    }
  }
  if (op->example[0]) {
    printf("    example:  %s\n", op->example);
    if (example_is_safe(op, m)) run_example(op);
  }
  bool takes_xt = false;
  for (int i = 0; i < nl; i++) if (strcmp(left[i], "xt") == 0) takes_xt = true;
  if (takes_xt) describe_own_word(op);
  /* related: other commands of the same category in the same module */
  if (m) {
    int base = module_first_op(m), shown = 0;
    for (int i = base; i < base + m->n_ops; i++) {
      if (i == idx || strcmp(ops[i].cat, op->cat) != 0) continue;
      if (shown == 0) printf("    see also: ");
      if (shown > 0 && shown % 12 == 0) printf("\n              ");
      printf("%s ", ops[i].name);
      shown++;
    }
    if (shown) printf("\n");
  }
  printf("\n");
}

static void describe_word(const user_word *w) {
  printf("\n" BOLD "%s" RESET "   a %s%s%s\n", w->name,
         w->is_macro ? "word from the module " : "user word",
         w->is_macro ? w->module : "", w->is_macro ? "" : " (user_words.txt)");
  word_print(stdout, w, "    ", NULL);
  printf("    (words have no declared stack picture; read the body right to left for what it consumes)\n\n");
}

static int describe_module(const char *name) {
  for (int mi = 0; mi < modules_count(); mi++) {
    const Module *m = module_at(mi);
    if (strcmp(m->name, name) != 0) continue;
    printf("\n" BOLD "module %s %s" RESET "   %s\n", m->name, m->version, m->summary);
    int base = module_first_op(m);
    for (int i = base; i < base + m->n_ops; i++)
      printf("    %-12s %-34s %s\n", ops[i].name, ops[i].effect, ops[i].help);
    printf("    'help <name>' for any of them\n\n");
    return 1;
  }
  for (int i = 0; i < word_module_count; i++) {
    if (strcmp(word_modules[i].name, name) != 0) continue;
    printf("\n" BOLD "word module %s %s" RESET "   %s\n", word_modules[i].name, word_modules[i].version,
           word_modules[i].summary ? word_modules[i].summary : "");
    for (int k = 0; k < macro_count; k++)
      if (strcmp(macros[k].module, name) == 0) word_print(stdout, &macros[k], "    ", NULL);
    printf("\n");
    return 1;
  }
  return 0;
}

static int describe_category(const char *name) {
  int shown = 0;
  for (int i = 0; i < n_ops; i++) {
    if (strcasecmp(ops[i].cat, name) != 0) continue;
    if (!shown) printf("\n" BOLD "%s" RESET "\n", ops[i].cat);
    printf("    %-12s %-34s %s\n", ops[i].name, ops[i].effect, ops[i].help);
    shown++;
  }
  if (shown) printf("\n");
  return shown;
}

static const char *ci_strstr(const char *hay, const char *needle) {
  size_t n = strlen(needle);
  if (n == 0) return hay;
  for (; *hay; hay++)
    if (strncasecmp(hay, needle, n) == 0) return hay;
  return NULL;
}

/* Names and descriptions containing the text, for "help holiday". */
static int apropos(const char *text) {
  int shown = 0;
  for (int i = 0; i < n_ops; i++) {
    if (!ci_strstr(ops[i].name, text) && !ci_strstr(ops[i].help, text)) continue;
    if (!shown) printf("\ncommands mentioning \"%s\":\n", text);
    printf("    %-12s %-34s %s\n", ops[i].name, ops[i].effect, ops[i].help);
    shown++;
  }
  for (int k = 0; k < word_count; k++)
    if (ci_strstr(words[k].name, text)) { word_print(stdout, &words[k], "    ", NULL); shown++; }
  for (int k = 0; k < macro_count; k++)
    if (ci_strstr(macros[k].name, text)) {
      char from[MAX_WORD_NAME + 8];
      snprintf(from, sizeof from, "   (%s)", macros[k].module);
      word_print(stdout, &macros[k], "    ", from);
      shown++;
    }
  if (shown) printf("\n");
  return shown;
}


/* ---- concept pages: what a thing is and how it is used, before the listings ---- */
typedef struct { const char *name; const char *text; } Topic;
static const Topic topics[] = {
  { "modules",
    "A module is a group of commands that plugs into the calculator, like a ROM in an HP-41.\n"
    "Every command belongs to exactly one module (help <name> says which), no two modules may\n"
    "define the same name, and from the stack all modules look the same. There are three kinds:\n"
    "\n"
    "  built in      compiled into mm41: core, decimal, finance, complex, special, matrices,\n"
    "                numerics, strings, registers, dates, programs. `make MODULES=\"...\"` builds a\n"
    "                calculator with a subset; core is always there.\n"
    "  word modules  a text file of word definitions, NAME.mm, in ~/.config/mm41/modules/:\n"
    "                first line  \\ module NAME VERSION SUMMARY\n"
    "                then        name body         or   : name body ;   one word per line\n"
    "                Every file there loads at startup; \"name\" use loads one now (by name,\n"
    "                or a path), \"name\" unuse removes it. At the prompt, use name and\n"
    "                unuse name alone on a line mean the same (TAB completes the name).\n"
    "                std.mm and const.mm ship with mm41.\n"
    "  shared objects   a compiled module, NAME.so, written in C against include/module.h:\n"
    "                `make shared-module DIR=path` builds it, \"path/NAME.so\" load loads it,\n"
    "                and ~/.config/mm41/modules/*.so load at startup. examples/modules/hello\n"
    "                is a complete one (two commands, 40 lines).\n"
    "\n"
    "  modules            what is loaded, with versions and word counts\n"
    "  help <module>      every command of one module, e.g. help finance\n"
    "  listfcns           everything, by module and category\n"
    "Manual: chapter Modules.\n" },
  { "words",
    "A word is a command you define: : name body ;  e.g.  : sq dup * ;  then  5 sq  gives 25.\n"
    "Words run like built-in commands, can call other words and themselves, and are what the\n"
    "numerical methods take as functions (@sq pushes a token for it). Inside a word:\n"
    "  flag if ... else ... then      begin ... flag until      begin ... flag while ... repeat\n"
    "  limit start do ... loop        i (loop index)  j        n +loop\n"
    "listwords shows yours, \"name\" delword deletes one, clrwords all; savewords writes them\n"
    "to ~/.config/mm41/user_words.txt, which loads at startup.\n"
    "A longer word goes over several lines: a line with : and no ; opens the definition, the\n"
    "prompt turns to ...> and the lines belong to it up to the one with the ; -- an empty line\n"
    "gives it up. The lines and their \\ comments are kept: \"name\" usage and edit <name> show\n"
    "them as written.\n"
    "  : hyp  dup *        \\ a squared\n"
    "         swap dup *   \\ b squared\n"
    "         + sqrt ;\n"
    "A family of words belongs in a word module (help modules). Manual: chapter Words.\n" },
  { "decimal",
    "A decimal is an exact 34-digit number for money (IBM decNumber, round half-even), the\n"
    "fifth stack type, shown with the glyph 𝔻. 0.1d 0.2d + is exactly 0.3; 0.1 0.2 + is not.\n"
    "  0.1d          a decimal literal;  2b forces a binary double\n"
    "  decimal       number mode: every literal is a decimal until `binary` (prompt MM-41[dec]>>)\n"
    "  >dec >bin     convert; x n round rounds half-even to n places\n"
    "Decimal absorbs binary: a decimal combined with a real gives a decimal. Arithmetic,\n"
    "percentages, comparisons, registers and the finance words take decimals; trigonometry,\n"
    "complex numbers, matrices and the numerical methods are binary and ask for >bin. A decimal\n"
    "used as a count, index, precision or flag is converted silently. Manual: chapter Decimal numbers.\n" },
  { "finance",
    "The finance module is MM-B1 rebuilt as a module. Three conventions throughout:\n"
    "  every word computes in decimals and leaves a decimal (2 setprec shows cents);\n"
    "  rates are in percent per period (0.5 i% is 6% a year paid monthly); the dated words\n"
    "  (xnpv xirr xprice xyield) take annual rates;\n"
    "  cash received is positive, cash paid is negative.\n"
    "Time value of money: store with n i% pv pmt fv, solve with ?n ?i% ?pv ?pmt ?fv, beg/end\n"
    "for the payment timing, tvm shows the registers, clrtvm clears them:\n"
    "    clrtvm 360 n 0.5 i% 300000 pv 0 fv ?pmt      -> -1798.65\n"
    "g% makes the payment grow: payment t is pmt (1+g%/100)^(t-1), pmt being the first one;\n"
    "?g% solves for the growth. 0 (the default) is the level annuity of the HP-12C:\n"
    "    clrtvm 25 n 4 i% 2 g% -30000 pmt 0 fv ?pv    -> 576871.69  (30000 a year, indexed 2%)\n"
    "Cash flows are vectors in time order, first at t = 0:  [5 1 $ -5000 1500 1500 1500 1500] irr\n"
    "Dates are \"d.m.yyyy\" strings or YYYYMMDD numbers. Manual: chapter Finance.\n" },
  { "workdays",
    "A workday is a Monday to Friday not in the holiday calendar. Excel's conventions:\n"
    "  d1 d2 workdays        both ends inclusive (NETWORKDAYS), negative if d2 < d1\n"
    "  date n workdayplus    n workdays later, start day not counted (WORKDAY)\n"
    "  date isworkday\n"
    "The calendar is empty (weekends only) until you install one:\n"
    "  \"us\" usehol           the US federal holidays (observed), remembered in config.txt (or: usehol us)\n"
    "  \"si\" usehol           Slovenia\n"
    "  \"name\" usehol         ~/.config/mm41/holidays/name.txt, one date per line (example.txt shows the format)\n"
    "hol shows it, clrhol removes it, \"us\" holidays and 2027 \"si\" yholidays push one as a vector.\n"
    "Manual: section Workdays and holidays.\n" },
  { "time",
    "Times and angles in the HP-41's H.MMSS form: the hours (or degrees) before the point, then two\n"
    "digits of minutes, two of seconds and any fraction of a second: 1.3045 is 1 h 30 min 45 s.\n"
    "  x hms              decimal hours to H.MMSS        1.5125 hms  -> 1.3045\n"
    "  h.mmss hr          H.MMSS to decimal hours        1.3045 hr   -> 1.5125     (both elementwise on a matrix)\n"
    "  a b hms+  a b hms- add and subtract in H.MMSS     7.30 1.45 hms+ -> 9.15     17.15 8.30 hms- -> 8.45\n"
    "  h.mmss hms>str     to \"HH:MM:SS\"                 str>hms reads \"HH:MM\" and \"HH:MM:SS\"\n"
    "A time string -- what now, sunrise, sunset, dawn and dusk give -- may stand wherever an H.MMSS number\n"
    "is expected:  \"17:55\" hr -> 17.916667     \"17:55\" \"7:20\" hms- -> 10.35     \"7:20\" 1.30 hms+ -> 8.50\n"
    "  time               the clock in H.MMSS, to the second (now is the same as a string)\n"
    "Multiplying or dividing goes through decimal hours: 3 shifts of 7.30 are  7.30 hr 3 * hms  -> 22.30.\n"
    "The day in Kranj at midsummer:\n"
    "  \"21.6.2026\" kranj sunset \"21.6.2026\" kranj sunrise hms-   -> 15.47  (15 h 47 min; hr makes it 15.783333 hours)\n"
    "Stopwatch: runsw starts (or continues), stopsw stops, rclsw reads it in H.MMSS, clrsw resets it.\n"
    "Manual: section Time in hours, minutes and seconds.\n" },
  { "stat",
    "Statistics work on vectors, real matrices with one row or one column, and leave reals:\n"
    "  v mean sd sem median skew kurt      v p quantile      x y cov      x y corr\n"
    "  v n movavg      v k hist (bin centre, count)\n"
    "Fits leave a row vector [a b r2]:  x y linfit (y=a+bx)  expfit (a e^bx)  logfit (a+b ln x)  powfit (a x^b)\n"
    "  X y ols -- beta        multiple regression on the columns of X, intercept added\n"
    "  X y olstab -- M r2     coefficient, standard error, t, p per row, and R^2\n"
    "  x y n polyfit          the least-squares polynomial of degree n, coefficients as pval and roots take them\n"
    "Tests leave the statistic, its degrees of freedom and the two-sided p, the p on top (the listing names them):\n"
    "  v mu ttest   x y ttest2 (Welch)   x y ttest2eq (pooled variance)   x y ttestpair      -- t df p\n"
    "  M chi2test (a table of counts)    obs expected chi2gof                                -- chi2 df p\n"
    "  y g anova -- F df1 df2 p   (g says which group each value is in);  y g anovatab prints the table\n"
    "  x y spearman -- rho   v rank\n"
    "Distributions: x df tcdf, p df tinv, chi2cdf chi2inv, x df1 df2 fcdf, finv, k n p binompdf/binomcdf,\n"
    "k mu poispdf/poiscdf; the normal is ncdf / nquant.\n"
    "Random (module random): n seed; one draw mu sigma rnorm, a b runif, mu rpois, rate rexp;\n"
    "n draws as a column n mu sigma normrnd, n a b unifrnd, n mu poisrnd, n m p binomrnd, n rate exprnd,\n"
    "n df trnd, n df chi2rnd; v resample (bootstrap), v shuffle; n @f sims runs a word n times and\n"
    "collects what it leaves; v mcstats -- [mean sd q05 q50 q95].  Manual: chapter Statistics and simulation.\n" },
  { "ode",
    "y' = f(t, y) with an adaptive Runge-Kutta-Fehlberg (4,5) driver, to the tolerance tol.\n"
    "The word takes t and y and leaves y':   : f swap drop chs ;   is y' = -y.\n"
    "  y0 t0 t1 n @f odeint -- M    the trajectory: n+1 rows of t and the state\n"
    "  y0 t0 t1 @f odesol -- y      the state at t1\n"
    "A system is the same with y a row vector: the word gets t and a 1 x k matrix and leaves a vector of k\n"
    "(1 1 ones * makes a 1 x 1 matrix from a real; join_h assembles the row). Manual: chapter Differential equations.\n" },
  { "mathpac",
    "What the HP-41C Math Pac had and MM-41 did not: triangles, a second set of axes, Fourier series;\n"
    "with them the 41's R-P and D-R keys and the number bases of the older pacs.\n"
    "Angles are radians here as everywhere: 30 d>r is thirty degrees, r>d goes back.\n"
    "  3 4 5 sss                  a triangle from its three sides (sas asa saa ssa ssa2 take other parts):\n"
    "                             a 2 x 3 matrix, the sides over the angles opposite them\n"
    "  3 4 5 sss trishow          prints it, the angles in degrees too; triarea is its area\n"
    "  [1 2] 30 d>r setframe      axes with their origin at (1, 2), turned by 30 degrees; then\n"
    "  [3 4] toframe              the point (3, 4) in those axes, and fromframe back (setframe3 in space)\n"
    "  3 4 r>p    5 0.9273 p>r    rectangular to polar and back\n"
    "  [1 2 3 2] 2 fourier        coefficients a_k b_k, k = 0..2, from four samples of one period\n"
    "  @f 64 fsample 5 fourier    the same for a word f, t -- f(t), with t counted in periods\n"
    "  ser 0.25 fourval           the series a quarter of the way through the period (fourpolar: amplitude, phase)\n"
    "  255 2 >base   \"ff\" hex>    number bases 2 to 36\n"
    "Manual: chapter The rest of the Math Pac.\n" },
  { "nav",
    "Great circles between places on the Earth. A place is its latitude and longitude in decimal\n"
    "degrees, north and east positive (as for sunrise). The location words of the std module leave\n"
    "the zone name as a third item; a zone name after a place is skipped, so they work as they are:\n"
    "  alexandria kranj gcdist           the distance in kilometres (divide by 1.852 for nautical miles)\n"
    "  alexandria kranj gcbearing        the direction of setting out, degrees clockwise from north\n"
    "  alexandria kranj 0.5 gcpoint      the point half way: lat lon\n"
    "  alexandria 90 1000 gcdest         where 1000 km on a bearing of 90 degrees lead: lat lon\n"
    "  38.8 -77.05 46.24 14.36 gcdist    the same with the numbers typed\n"
    "The Earth is taken as a sphere of its mean radius, 6371.0088 km: right to about half a percent.\n"
    "Manual: chapter Great circles.\n" },
  { "bits",
    "Whole numbers as words of bits. The word is 32 bits wide until n setwsize changes it (1 to 53;\n"
    "wsize tells). A command takes a number from 0 to 2^wsize - 1, or a negative one, which stands\n"
    "for its two's complement, and leaves a number from 0 to 2^wsize - 1.\n"
    "  12 10 band   bor   bxor       and, or, exclusive or          0 bnot       every bit inverted\n"
    "  1 4 shl    256 4 shr          shifts (what leaves is lost)   x n rol ror  rotations (it comes back)\n"
    "  5 2 bit                       bit 2 of 5, bit 0 the lowest   255 bitcount  how many bits are set\n"
    "  4294967295 signed             the word read as a signed number: -1\n"
    "  0 bnot >hex    x 2 >base      the patterns themselves, by the number bases of mathpac\n"
    "Manual: chapter Whole numbers as bits.\n" },
  { "survival",
    "Lifetime distributions, life tables, annuities and the estimators of survival analysis.\n"
    "Select a law once, with its parameters; every other word then takes only the age or time:\n"
    "  \"exponential\" [lambda] setlaw      h = lambda           \"gompertz\" [b c] setlaw       h = b e^(ct)\n"
    "  \"makeham\" [a b c] setlaw          h = a + b e^(ct)     \"weibull\" [k lambda] setlaw   reliability\n"
    "  \"siler\" [a1 b1 a2 a3 b3] setlaw   infant+background+senescent     \"loglogistic\" [alpha beta]\n"
    "  \"lognormal\" [mu sigma] setlaw     \"gamma\" [k theta] setlaw        law shows it, lawpar leaves the vector\n"
    "Then:  t surv haz cumhaz lifepdf lifecdf    p lifeinv    lifemean lifemed lifevar lifemode\n"
    "  t elife (expected remaining life)   x curtate   x n tpx nqx   x px qx lx   x0 x1 lifetab (age lx dx qx ex)\n"
    "  x i ax (annuity-due of 1 a year at i%)   x n i axn   x i Ax (insurance of 1)   x n i Axn\n"
    "From data (times, and 1 for an event / 0 for censored):  t e km   t e nelsonaalen   t1 e1 t2 e2 logrank\n"
    "  t e lifefit   fits the current law by maximum likelihood; the estimates become current.\n"
    "From a life table:  x q lawfit (ages and qx)   x l lawfitl (ages and lx)   least squares, estimates become current.\n"
    "  \"gompertz\" [0.0001 0.09] setlaw 65 elife        -> 11.876902  Manual: chapter Survival analysis.\n" },
  { "income",
    "Income and wealth distributions, inequality and poverty measures, each for a fitted family and for data.\n"
    "Select a family once:  \"dagum\" [a b p] setdist   \"singhmaddala\" [a b q]   \"pareto\" [xm alpha]\n"
    "  \"lognormal\" [mu sigma]   \"fisk\" [a b]   \"gamma\" [k theta]   \"weibull\" [k lambda]      dist shows it\n"
    "Then:  x incpdf inccdf   p incq   incmean incvar incmed incmode   gini theil mld   eps atkinson\n"
    "  p lorenz   n lorenzm   p1 p2 share   p top (0.1: top 10%)   deciles   palma   p1 p2 qratio (P90/P10)\n"
    "  z headcount   z povgap   z alpha fgt   v incfit (maximum likelihood; the estimates become current)\n"
    "From published shares:  [3.1 8.3 14.1 22.7 51.9] incfits (quintile or decile shares)   p L incfitl (Lorenz points)\n"
    "From a vector of incomes, no family assumed:  v ginid theild mldd   v eps atkinsond   v n lorenzd\n"
    "  v decilesd   v palmad   v p topd   v z headcountd povgapd   v z alpha fgtd\n"
    "  \"dagum\" [3.5 20000 0.8] setdist gini           -> 0.302546   Manual: chapter Income distribution.\n" },
  { "plot",
    "Graphs in the terminal, with an SVG export for documents. A figure holds up to eight series;\n"
    "a plot word adds one and draws the figure, replacing it unless hold is on.\n"
    "  x y plot        a line        x y scatter   points        x y steps   a step function\n"
    "  x h bars        bars          v k hplot     histogram     M mplot     columns 2.. against column 1\n"
    "  a b @f fplot    the word (x -- y) over [a,b]; failures leave gaps      hold / nohold   show   pclear\n"
    "  \"t\" ptitle  \"x\" pxlabel  \"y\" pylabel  \"a,b\" plegend   pxlog pylog plin   pgrid   a b pxrange pyrange  pauto\n"
    "  w h psize (0 0: the terminal)   \"fig.svg\" psvg (vector graphics)   \"fig.txt\" ptxt\n"
    "  0 10 @sin fplot hold 0 10 @cos fplot          two curves, named after the words\n"
    "  [2 3 3 5 8 9] [1 1 0 1 1 0] km dup 0 getcol swap 1 getcol steps     a Kaplan-Meier curve\n"
    "  : f swap drop chs ; 1 0 5 100 @f odeint mplot                       an ODE trajectory\n"
    "Manual: chapter Graphs.\n" },
  { "numerics",
    "The numerical methods take a function as an execution token: @name, for a word or a command.\n"
    "  a b @f integrate     a b @f romberg      a b @f fzero       x @f solve\n"
    "  a b @f minimize      x @f deriv          lo hi @f fsum      lo hi @f fprod     @f exec\n"
    "The function is usually a word of your own, defined on its own line; it takes x from the\n"
    "stack and leaves f(x):   : f dup * 2 - ;   0 3 @f fzero  -> 1.414214     0 3 @f integrate  -> 3\n"
    "A function with a parameter: fix the parameter inside the word, or keep it in a register.\n"
    "  : j2 2 besselj ;   0 10 @j2 integrate  -> 0.980066      (besselj is x n -- Jn(x); n fixed at 2)\n"
    "  2 0 sto   : jn 0 rcl besselj ;   0 10 @jn integrate       (n in register 0; 3 0 sto changes it)\n"
    "  : k 0 rcl * sin ;   0 pi @k integrate                   (sin kx with k in register 0)\n"
    "Built-ins and words from word modules work the same way: @sin, @exp, @npdf. fsum and fprod\n"
    "call the word with the integer i; odeint and odesol with t y (help odeint); sims with nothing.\n"
    "help <command> shows an example with a word of your own for every command that takes @f.\n"
    "x tol sets the tolerance (kept in config.txt); nevals and interr report the last call.\n"
    "Manual: chapter Numerical methods.\n" },
  { "syntax",
    "Tokens are separated by spaces; numbers go on the stack, commands take their arguments\n"
    "from it (3 4 + is 7). Numbers 3 -1.2e-4 .5, decimals 0.1d, complex (1,2), strings \"text\",\n"
    "matrices [rows cols $ a11 a12 ...] or [rows, cols, \"file\"]. Comments start with \\ or #.\n"
    "The stack prints after every line, [0] at the bottom (or as an HP-41, HP-12C or HP-48 display\n"
    "would show it: skin hp41, skin hp12c, skin hp48, skin hp48px; skin plain); undo restores the previous\n"
    "stack, q quits. help <name> describes any command; manual <chapter or word> opens the manual there;\n"
    "tutor walks you through the calculator a step at a time, examples <chapter> prints the same as a cookbook.\n"
    "Matrices: [1 2 3] is a row vector, [1 2; 3 4] a 2 x 2 matrix (a semicolon ends a row), and the\n"
    "older [rows cols $ elements] form is what the calculator writes back.\n"
    "Commands that take a name take a string: \"const\" use, \"us\" usehol, \"f.so\" load. A line\n"
    "that is only such a command (use unuse load run batch usehol) and one bare name means\n"
    "the same: use const, usehol us. Anything longer is evaluated as written.\n"
    "Manual: chapter Entering data.\n" },
};

const char *help_topic_name(int i) {
  return i >= 0 && (size_t)i < sizeof topics / sizeof topics[0] ? topics[i].name : NULL;
}

static int describe_topic(const char *name) {
  for (size_t i = 0; i < sizeof topics / sizeof topics[0]; i++) {
    if (strcasecmp(topics[i].name, name) != 0) continue;
    printf("\n" BOLD "%s" RESET "\n%s\n", topics[i].name, topics[i].text);
    return 1;
  }
  return 0;
}

void help_topic(const char *topic) {
  skip_stack_printing = true;
  while (*topic == ' ' || *topic == '\t') topic++;
  char t[128];
  snprintf(t, sizeof t, "%s", topic);
  size_t n = strlen(t);
  while (n > 0 && (t[n - 1] == ' ' || t[n - 1] == '\t' || t[n - 1] == '\n')) t[--n] = '\0';
  if (n >= 2 && t[0] == '"' && t[n - 1] == '"') { t[n - 1] = '\0'; memmove(t, t + 1, n - 1); n -= 2; }
  if (n == 0) { help_menu(); return; }

  if (!strcmp(t, "help")) {
    printf("\n" BOLD "help" RESET "\n");
    printf("    help                 the overview\n");
    printf("    help <topic>         a short introduction: modules, words, decimal, finance, workdays, time, numerics, stat, ode, mathpac, nav, bits, syntax\n");
    printf("    help <command>       one command: stack entries, result, example (run when harmless)\n");
    printf("    help <module>        every command of a module, e.g. help finance\n");
    printf("    help <category>      every command of a category, e.g. help Stack\n");
    printf("    help <word>          a user word's definition\n");
    printf("    help <text>          commands whose name or description mentions the text\n");
    printf("    listfcns  modules    the complete listings\n\n");
    return;
  }
  if (describe_topic(t)) {                      /* the concept first, then the listing of the same name */
    if (!strcmp(t, "modules")) list_modules();
    else describe_module(t);
    return;
  }
  int idx = find_op(t);
  if (idx >= 0) { describe_op(idx); return; }
  user_word *w = find_word(t);
  if (w) { describe_word(w); return; }
  if (describe_module(t)) return;
  if (describe_category(t)) return;
  if (apropos(t)) return;
  printf("nothing called \"%s\": no command, word, module or category, and no description mentions it\n", t);
}
