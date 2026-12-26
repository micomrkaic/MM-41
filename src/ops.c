#define _POSIX_C_SOURCE 200809L
/*
 * This file is part of MM-41
 *
 * MM-41 is free software: 
 * you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * MM-41 is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with MM-41. If not, see <https://www.gnu.org/licenses/>.
 */

#include "errors.h"
#include <gsl/gsl_math.h>
#include <math.h>
#include <readline/history.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ops.h"
#include "skins.h"
#include "labels.h"
#include "manual.h"
#include "tutor.h"
#include "viewedit.h"
#include "module.h"
#include "dec_ops.h"
#include "decimal.h"
#include "binary_fun.h"
#include "compare_fun.h"
#include "globals.h"
#include "help.h"
#include "math_helpers.h"
#include "print_fun.h"
#include "stack_io.h"
#include "unary_fun.h"
#include "words.h"
#include "eval_fun.h"

/* ---- argument helpers shared with the modules ---- */
int pop_string_arg(Stack *stack, const char *what, char **out) {
  stack_element t = pop(stack);
  if (t.type != TYPE_STRING) {
    stack_element_free(&t);
    return mm_error("%s: expected a string on the stack", what);
  }
  *out = t.string;
  return 0;
}

int pop_real_arg(Stack *stack, const char *what, double *out) {
  stack_coerce_real(stack, 0);
  if (stack->items[stack->top].type != TYPE_REAL) return mm_error("%s: expected a real number", what);
  *out = pop(stack).real;
  return 0;
}

int real_to_long(double x, long lo, long hi, const char *what, long *out) {
  if (isnan(x)) return mm_error("%s: not a number", what);
  if (!(x >= (double)lo && x <= (double)hi)) {
    if (hi >= MM41_MAX_COUNT * 100) return mm_error("%s: must be at least %ld", what, lo);
    return mm_error("%s: must be between %ld and %ld", what, lo, hi);
  }
  *out = (long)x;
  return 0;
}

int pop_long_arg(Stack *stack, const char *what, long lo, long hi, long *out) {
  double x;
  if (pop_real_arg(stack, what, &x)) return -1;
  return real_to_long(x, lo, hi, what, out);
}

int matrix_dims_ok(double rows, double cols, const char *what) {
  if (isnan(rows) || isnan(cols) || rows < 1 || cols < 1)
    return mm_error("%s: a matrix needs at least one row and one column", what), 0;
  if (rows > (double)MM41_MAX_CELLS || cols > (double)MM41_MAX_CELLS || rows * cols > (double)MM41_MAX_CELLS)
    return mm_error("%s: %.0f by %.0f is too large a matrix (the limit is %ld cells)", what, rows, cols, MM41_MAX_CELLS), 0;
  return 1;
}

int pop_two_reals(Stack *stack, const char *what, double *y, double *x) {
  stack_coerce_real(stack, 0); stack_coerce_real(stack, 1);
  if (stack->items[stack->top].type != TYPE_REAL || stack->items[stack->top - 1].type != TYPE_REAL)
    return mm_error("%s: needs two real numbers", what);
  *x = pop(stack).real;
  *y = pop(stack).real;
  return 0;
}

static int op_eval(Stack *stack) {
  char *s;
  if (pop_string_arg(stack, "eval", &s) != 0) return 0;
  bool was_open = definition_open();
  evaluate_line(stack, s);
  if (!was_open) definition_end_of_input("eval");
  free(s);
  return 0;
}

static int op_batch(Stack *stack) {
  char *s;
  if (pop_string_arg(stack, "batch", &s) != 0) return 0;
  run_batch(stack, s);
  free(s);
  return 0;
}

static int op_modules(Stack *stack) { (void)stack; list_modules(); skip_stack_printing = true; return 0; }
static int op_pm(Stack *stack) { print_matrix(stack); skip_stack_printing = true; return 0; }
static int op_use(Stack *stack) {
  char *s; if (pop_string_arg(stack, "use", &s) != 0) return 0;
  use_word_module(s); free(s); return 0;
}
static int op_load(Stack *stack) {
  char *s; if (pop_string_arg(stack, "load", &s) != 0) return 0;
  load_shared_module(s); free(s); return 0;
}
static int op_unuse(Stack *stack) {
  char *s; if (pop_string_arg(stack, "unuse", &s) != 0) return 0;
  unuse_word_module(s); free(s); return 0;
}

/* ---- small operations that live here ---- */

/* n roll: move the item at depth n (0 = top) to the top; 1 roll = swap. */
static int op_roll_n(Stack *stack) {
  stack_coerce_real(stack, 0);
  stack_element e = pop(stack);
  if (e.type != TYPE_REAL || !whole_in(e.real, 0, STACK_SIZE)) {
    stack_element_free(&e);
    return mm_error("roll: depth must be a non-negative integer");
  }
  stack_roll(stack, (int)e.real);
  return 0;
}

/* n pick: copy the item at depth n (0 = top) to the top; 0 pick = dup. */
static int op_pick(Stack *stack) {
  stack_coerce_real(stack, 0);
  stack_element e = pop(stack);
  if (e.type != TYPE_REAL || !whole_in(e.real, 0, STACK_SIZE)) {
    stack_element_free(&e);
    return mm_error("pick: depth must be a non-negative integer");
  }
  int n = (int)e.real;
  if (stack->top - n < 0) return mm_error("pick: depth %d exceeds the stack", n);
  if (stack->top + 1 >= STACK_SIZE) return mm_error("Stack overflow");
  if (stack_element_clone(&stack->items[stack->top + 1], &stack->items[stack->top - n]) != 0)
    return mm_error("pick: failed to copy element");
  stack->top++;
  return 0;
}

static int op_depth(Stack *stack) { push_real(stack, stack->top + 1); return 0; }

/* The percentage keys and mod have a decimal path: y x -- y r */
static int dec_two(Stack *stack, const char *what, mm_dec *y, mm_dec *x) {
  const stack_element *ey = &stack->items[stack->top - 1], *ex = &stack->items[stack->top];
  if (ey->type == TYPE_DECIMAL) *y = ey->dec; else if (ey->type == TYPE_REAL) dec_from_double(y, ey->real);
  else return mm_error("%s: needs two numbers", what);
  if (ex->type == TYPE_DECIMAL) *x = ex->dec; else if (ex->type == TYPE_REAL) dec_from_double(x, ex->real);
  else return mm_error("%s: needs two numbers", what);
  return 0;
}
static int op_pct(Stack *stack) {          /* y x -- y y*x/100  (HP %) */
  if (dec_involved2(stack)) {
    mm_dec y, x, h, t, r;
    if (dec_two(stack, "%", &y, &x)) return -1;
    dec_from_long(&h, 100);
    if (dec_mul(&t, &y, &x) || dec_div(&r, &t, &h)) return -1;
    stack->top -= 2; push_decimal(stack, &y); push_decimal(stack, &r); return 0;
  }
  double y, x;
  if (pop_two_reals(stack, "%", &y, &x)) return 0;
  push_real(stack, y); push_real(stack, y * x / 100.0); return 0;
}
static int op_pctt(Stack *stack) {         /* y x -- y 100*x/y  (HP %T) */
  if (dec_involved2(stack)) {
    mm_dec y, x, h, t, r;
    if (dec_two(stack, "%t", &y, &x)) return -1;
    if (dec_is_zero(&y)) return mm_error("%%t: total is zero");
    dec_from_long(&h, 100);
    if (dec_mul(&t, &x, &h) || dec_div(&r, &t, &y)) return -1;
    stack->top -= 2; push_decimal(stack, &y); push_decimal(stack, &r); return 0;
  }
  double y, x;
  if (pop_two_reals(stack, "%t", &y, &x)) return 0;
  if (y == 0.0) return mm_error("%%t: total is zero");
  push_real(stack, y); push_real(stack, 100.0 * x / y); return 0;
}
static int op_pctchg(Stack *stack) {       /* y x -- y 100*(x-y)/y  (HP delta%) */
  if (dec_involved2(stack)) {
    mm_dec y, x, h, d, t, r;
    if (dec_two(stack, "%chg", &y, &x)) return -1;
    if (dec_is_zero(&y)) return mm_error("%%chg: base is zero");
    dec_from_long(&h, 100);
    if (dec_sub(&d, &x, &y) || dec_mul(&t, &d, &h) || dec_div(&r, &t, &y)) return -1;
    stack->top -= 2; push_decimal(stack, &y); push_decimal(stack, &r); return 0;
  }
  double y, x;
  if (pop_two_reals(stack, "%chg", &y, &x)) return 0;
  if (y == 0.0) return mm_error("%%chg: base is zero");
  push_real(stack, y); push_real(stack, 100.0 * (x - y) / y); return 0;
}
static int op_mod(Stack *stack) {          /* floored modulo, sign of x */
  if (dec_involved2(stack)) {
    mm_dec y, x, q, r, t;
    if (dec_two(stack, "mod", &y, &x)) return -1;
    if (dec_is_zero(&x)) return mm_error("mod: modulus is zero");
    /* r = y - x*floor(y/x) */
    if (dec_div(&q, &y, &x)) return -1;
    { decContext c = dec_ctx; c.round = DEC_ROUND_FLOOR; decContextZeroStatus(&c); decNumberToIntegralValue(&t, &q, &c); }
    if (dec_mul(&q, &x, &t) || dec_sub(&r, &y, &q)) return -1;
    stack->top -= 2; push_decimal(stack, &r); return 0;
  }
  double y, x;
  if (pop_two_reals(stack, "mod", &y, &x)) return 0;
  if (x == 0.0) return mm_error("mod: modulus is zero");
  double r = fmod(y, x);
  if (r != 0.0 && ((r < 0) != (x < 0))) r += x;
  push_real(stack, r); return 0;
}
static int op_fact(Stack *stack) {
  if (stack->items[stack->top].type != TYPE_REAL) return mm_error("fact: needs a real number");
  double x = pop(stack).real;
  if (x < 0.0 && x == floor(x)) return mm_error("fact: negative integer");
  double r = tgamma(x + 1.0);
  if (!isfinite(r)) return mm_error("fact: overflow");
  push_real(stack, x == floor(x) && x <= 22 ? round(r) : r); return 0;
}
static int op_ncr(Stack *stack) {
  double n, k;
  if (pop_two_reals(stack, "ncr", &n, &k)) return 0;
  if (!whole_in(n, 0, 1e15) || !whole_in(k, 0, n)) return mm_error("ncr: need integers 0 <= k <= n");
  if (k > n - k) k = n - k;
  double r = 1.0;
  if (k <= 10000) for (double i = 1.0; i <= k; i += 1.0) r = r * (n - k + i) / i;
  else r = exp(lgamma(n + 1) - lgamma(k + 1) - lgamma(n - k + 1));     /* a loop of k steps would not end in a lifetime */
  if (!isfinite(r)) return mm_error("ncr: overflow");
  push_real(stack, r < 9007199254740992.0 ? round(r) : r); return 0;
}
static int op_npr(Stack *stack) {
  double n, k;
  if (pop_two_reals(stack, "npr", &n, &k)) return 0;
  if (!whole_in(n, 0, 1e15) || !whole_in(k, 0, n)) return mm_error("npr: need integers 0 <= k <= n");
  double r = 1.0;
  if (k <= 10000) for (double i = n - k + 1.0; i <= n && isfinite(r); i += 1.0) r *= i;
  else r = exp(lgamma(n + 1) - lgamma(n - k + 1));
  if (!isfinite(r)) return mm_error("npr: overflow");
  push_real(stack, r); return 0;
}

static int op_add(Stack *stack) { (void)stack; (void)(add_top_two(stack)); return 0; }
static int op_sub(Stack *stack) { (void)stack; (void)(sub_top_two(stack)); return 0; }
static int op_mul(Stack *stack) { (void)stack; (void)(mul_top_two(stack)); return 0; }
static int op_div(Stack *stack) { (void)stack; (void)(div_top_two(stack)); return 0; }
static int op_pow_(Stack *stack) { (void)stack; (void)(pow_top_two(stack)); return 0; }
static int op_pow(Stack *stack) { (void)stack; (void)(pow_top_two(stack)); return 0; }
static int op_dot_mul(Stack *stack) { (void)stack; (void)(dot_mult_top_two(stack)); return 0; }
static int op_dot_div(Stack *stack) { (void)stack; (void)(dot_div_top_two(stack)); return 0; }
static int op_dot_pow(Stack *stack) { (void)stack; (void)(dot_pow_top_two(stack)); return 0; }
static int op_chs(Stack *stack) { (void)stack; (void)(chs_wrapper(stack)); return 0; }
static int op_inv(Stack *stack) { (void)stack; (void)(inv_wrapper(stack)); return 0; }
static int op_abs(Stack *stack) { (void)stack; (void)(abs_wrapper(stack)); return 0; }
static int op_sqrt(Stack *stack) { (void)stack; (void)(sqrt_wrapper(stack)); return 0; }
static int op_frac(Stack *stack) { (void)stack; (void)(frac_wrapper(stack)); return 0; }
static int op_intg(Stack *stack) { (void)stack; (void)(intg_wrapper(stack)); return 0; }
static int op_exp(Stack *stack) { (void)stack; (void)(exp_wrapper(stack)); return 0; }
static int op_ln(Stack *stack) { (void)stack; (void)(ln_wrapper(stack)); return 0; }
static int op_log(Stack *stack) { (void)stack; (void)(log_wrapper(stack)); return 0; }
static int op_sin(Stack *stack) { (void)stack; (void)(sin_wrapper(stack)); return 0; }
static int op_cos(Stack *stack) { (void)stack; (void)(cos_wrapper(stack)); return 0; }
static int op_tan(Stack *stack) { (void)stack; (void)(tan_wrapper(stack)); return 0; }
static int op_asin(Stack *stack) { (void)stack; (void)(asin_wrapper(stack)); return 0; }
static int op_acos(Stack *stack) { (void)stack; (void)(acos_wrapper(stack)); return 0; }
static int op_atan(Stack *stack) { (void)stack; (void)(atan_wrapper(stack)); return 0; }
static int op_sinh(Stack *stack) { (void)stack; (void)(sinh_wrapper(stack)); return 0; }
static int op_cosh(Stack *stack) { (void)stack; (void)(cosh_wrapper(stack)); return 0; }
static int op_tanh(Stack *stack) { (void)stack; (void)(tanh_wrapper(stack)); return 0; }
static int op_asinh(Stack *stack) { (void)stack; (void)(asinh_wrapper(stack)); return 0; }
static int op_acosh(Stack *stack) { (void)stack; (void)(acosh_wrapper(stack)); return 0; }
static int op_atanh(Stack *stack) { (void)stack; (void)(atanh_wrapper(stack)); return 0; }
static int op_pi(Stack *stack) { (void)stack; (void)(push_real(stack, M_PI)); return 0; }
static int op_e(Stack *stack) { (void)stack; (void)(push_real(stack, exp(1.0))); return 0; }
static int op_gravity(Stack *stack) { (void)stack; (void)(push_real(stack, 9.80665)); return 0; }
static int op_inf(Stack *stack) { (void)stack; (void)(push_real(stack, INFINITY)); return 0; }
static int op_nan(Stack *stack) { (void)stack; (void)(push_real(stack, NAN)); return 0; }
static int op_eq(Stack *stack) { (void)stack; (void)(dot_cmp_top_two(stack, CMP_EQ)); return 0; }
static int op_neq(Stack *stack) { (void)stack; (void)(dot_cmp_top_two(stack, CMP_NE)); return 0; }
static int op_lt(Stack *stack) { (void)stack; (void)(dot_cmp_top_two(stack, CMP_LT)); return 0; }
static int op_leq(Stack *stack) { (void)stack; (void)(dot_cmp_top_two(stack, CMP_LE)); return 0; }
static int op_gt(Stack *stack) { (void)stack; (void)(dot_cmp_top_two(stack, CMP_GT)); return 0; }
static int op_geq(Stack *stack) { (void)stack; (void)(dot_cmp_top_two(stack, CMP_GE)); return 0; }
static int op_and(Stack *stack) { (void)stack; (void)(dot_cmp_top_two(stack, CMP_AND)); return 0; }
static int op_or(Stack *stack) { (void)stack; (void)(dot_cmp_top_two(stack, CMP_OR)); return 0; }
static int op_not(Stack *stack) { (void)stack; (void)(logical_not_wrapper(stack)); return 0; }
static int op_dup(Stack *stack) { (void)stack; (void)(stack_dup(stack)); return 0; }
static int op_drop(Stack *stack) { (void)stack; (void)(pop_and_free(stack)); return 0; }
static int op_swap(Stack *stack) { (void)stack; (void)(swap(stack)); return 0; }
static int op_over(Stack *stack) { (void)stack; (void)(stack_over(stack)); return 0; }
static int op_nip(Stack *stack) { (void)stack; (void)(stack_nip(stack)); return 0; }
static int op_tuck(Stack *stack) { (void)stack; (void)(stack_tuck(stack)); return 0; }
static int op_clst(Stack *stack) { (void)stack; (void)(free_stack(stack)); return 0; }
static int op_savestack(Stack *stack) { (void)stack; (void)(save_stack_to_file(stack, STACK_PATH)); return 0; }
static int op_loadstack(Stack *stack) { (void)stack; (void)(load_stack_from_file(stack, STACK_PATH)); return 0; }
static int op_print(Stack *stack) { (void)stack; (void)(print_top_scalar(stack)); return 0; }
static int op_ps(Stack *stack) { (void)stack; (void)(print_stack(stack, NULL)); return 0; }
static int op_setprec(Stack *stack) { (void)stack; (void)(set_print_precision(stack)); return 0; }
static int op_sfs(Stack *stack) { (void)stack; (void)(swap_fixed_scientific()); return 0; }
static int op_labels(Stack *stack) {
  (void)stack;
  labels_on = !labels_on;
  printf(labels_on ? "Results are shown by name in the stack listing (labels turns it off).\n"
                   : "Results are shown without their names (labels turns them on).\n");
  skip_stack_printing = true;
  return 0;
}
static int op_listwords(Stack *stack) { (void)stack; (void)(list_words()); return 0; }
static int op_listmacros(Stack *stack) { (void)stack; (void)(list_macros()); return 0; }
static int op_loadwords(Stack *stack) { (void)stack; (void)(load_words_from_file()); return 0; }
static int op_savewords(Stack *stack) { (void)stack; (void)(save_words_to_file()); return 0; }
static int op_delword(Stack *stack) { (void)stack; (void)(delete_word(stack)); return 0; }
static int op_clrwords(Stack *stack) { (void)stack; (void)(clear_words()); return 0; }
static int op_manual(Stack *stack) { (void)stack; manual_open(NULL); return 0; }
static int op_tutor(Stack *stack) { tutor_line("", stack); return 0; }
static int op_examples(Stack *stack) { (void)stack; examples_line(""); return 0; }
static int op_dot(Stack *stack) { print_top_plain(stack); stack_element e = pop(stack); stack_element_free(&e); return 0; }
static int op_exit(Stack *stack) {
  double n;
  if (pop_real_arg(stack, "exit", &n) != 0) return -1;
  if (n < 0 || n > 255 || n != floor(n)) return mm_error("exit: the status must be a whole number from 0 to 255");
  exit_status = (int)n;
  return 0;
}
static int op_env(Stack *stack) {
  if (stack->items[stack->top].type != TYPE_STRING) return mm_error("env: needs the variable's name as a string");
  const char *v = getenv(stack->items[stack->top].string);
  if (!v) return mm_error("env: %s is not set", stack->items[stack->top].string);
  stack_element e = pop(stack); stack_element_free(&e);
  push_string(stack, v);
  return 0;
}
static int op_help(Stack *stack) { (void)stack; (void)(help_menu()); return 0; }
static int op_listfcns(Stack *stack) { (void)stack; (void)(list_all_functions_sorted()); return 0; }
static int op_clrhist(Stack *stack) { (void)stack; (void)(clear_history()); return 0; }

static const Op core_table[] = {
  /* ---- Arithmetic ---- */
  { "+", 2, op_add, "Arithmetic", "y x -- y+x", "add scalars or matrices; a scalar added to a matrix is added elementwise", "3 4 +" },
  { "-", 2, op_sub, "Arithmetic", "y x -- y-x", "subtract scalars or matrices (a scalar elementwise)", "10 4 -" },
  { "*", 2, op_mul, "Arithmetic", "y x -- y*x", "multiply scalars, or matrix product for matrices", "[2 2 $ 1 2 3 4] [2 1 $ 1 1] *" },
  { "/", 2, op_div, "Arithmetic", "y x -- y/x", "divide scalars, or a matrix by a scalar; division by zero is an error", "1 3 /" },
  { "^", 2, op_pow_, "Arithmetic", "y x -- y^x", "power; a square matrix to an integer power is a matrix power; a negative base with a fractional exponent promotes to complex", "2 10 ^" },
  { "pow", 2, op_pow, "Arithmetic", "y x -- y^x", "power (alias of ^)", "2 10 pow" },
  { ".*", 2, op_dot_mul, "Arithmetic", "A B -- A.*B", "elementwise matrix product", "[2 2 $ 1 2 3 4] [2 2 $ 1 1 2 2] .*" },
  { "./", 2, op_dot_div, "Arithmetic", "A B -- A./B", "elementwise division (matrix or scalar operands)", "[2 2 $ 1 2 3 4] [2 2 $ 1 2 1 2] ./" },
  { ".^", 2, op_dot_pow, "Arithmetic", "A B -- A.^B", "elementwise power (matrix or scalar operands)", "[2 2 $ 1 2 3 4] 2 .^" },
  { "chs", 1, op_chs, "Arithmetic", "x -- -x", "change sign (elementwise for matrices)", "5 chs" },
  { "inv", 1, op_inv, "Arithmetic", "x -- 1/x", "reciprocal (elementwise for matrices; see minv for the matrix inverse)", "4 inv" },
  { "abs", 1, op_abs, "Arithmetic", "z -- |z|", "absolute value; magnitude for complex; elementwise for matrices", "(3,4) abs" },
  { "sqrt", 1, op_sqrt, "Arithmetic", "x -- sqrt(x)", "square root; a negative real promotes to complex", "-4 sqrt" },
  { "%", 2, op_pct, "Arithmetic", "y x -- y y*x/100", "percent of y (HP %; keeps y)", "200 25 %" },
  { "%t", 2, op_pctt, "Arithmetic", "y x -- y 100*x/y", "x as a percent of the total y (HP %T; keeps y)", "200 50 %t" },
  { "%chg", 2, op_pctchg, "Arithmetic", "y x -- y 100*(x-y)/y", "percent change from y to x (HP delta%; keeps y)", "80 100 %chg" },
  { "mod", 2, op_mod, "Arithmetic", "y x -- mod(y,x)", "floored modulo (result has the sign of x)", "-7 3 mod" },
  { "fact", 1, op_fact, "Arithmetic", "x -- x!", "factorial; Gamma(x+1) for non-integers", "5 fact" },
  { "ncr", 2, op_ncr, "Arithmetic", "n k -- C(n,k)", "combinations", "52 5 ncr" },
  { "npr", 2, op_npr, "Arithmetic", "n k -- P(n,k)", "permutations", "10 3 npr" },
  { "frac", 1, op_frac, "Arithmetic", "x -- frac(x)", "fractional part, x - intg(x), with the sign of x", "3.7 frac" },
  { "intg", 1, op_intg, "Arithmetic", "x -- int(x)", "integer part, truncated toward zero as on HP calculators (-3.7 gives -3)", "3.7 intg" },
  /* ---- Exp/Log ---- */
  { "exp", 1, op_exp, "Exp/Log", "x -- e^x", "exponential (elementwise for matrices)", "1 exp" },
  { "ln", 1, op_ln, "Exp/Log", "x -- ln(x)", "natural logarithm; a negative real promotes to complex", "10 ln" },
  { "log", 1, op_log, "Exp/Log", "x -- log10(x)", "base-10 logarithm; a negative real promotes to complex", "100 log" },
  /* ---- Trigonometry ---- */
  { "sin", 1, op_sin, "Trigonometry", "z -- sin(z)", "sine of a real or complex argument (radians); elementwise for matrices", "0.5 sin" },
  { "cos", 1, op_cos, "Trigonometry", "z -- cos(z)", "cosine of real or complex argument", "1 cos" },
  { "tan", 1, op_tan, "Trigonometry", "z -- tan(z)", "tangent of real or complex argument", "0.3 tan" },
  { "asin", 1, op_asin, "Trigonometry", "z -- asin(z)", "inverse sine (principal value)", "0.5 asin" },
  { "acos", 1, op_acos, "Trigonometry", "z -- acos(z)", "inverse cosine (principal value)", "0.5 acos" },
  { "atan", 1, op_atan, "Trigonometry", "z -- atan(z)", "inverse tangent (principal value)", "1 atan" },
  { "sinh", 1, op_sinh, "Trigonometry", "z -- sinh(z)", "hyperbolic sine", "1 sinh" },
  { "cosh", 1, op_cosh, "Trigonometry", "z -- cosh(z)", "hyperbolic cosine", "1 cosh" },
  { "tanh", 1, op_tanh, "Trigonometry", "z -- tanh(z)", "hyperbolic tangent", "1 tanh" },
  { "asinh", 1, op_asinh, "Trigonometry", "z -- asinh(z)", "inverse hyperbolic sine", "1 asinh" },
  { "acosh", 1, op_acosh, "Trigonometry", "z -- acosh(z)", "inverse hyperbolic cosine", "2 acosh" },
  { "atanh", 1, op_atanh, "Trigonometry", "z -- atanh(z)", "inverse hyperbolic tangent", "0.5 atanh" },
  /* ---- Constants ---- */
  { "pi", 0, op_pi, "Constants", "-- π", "push π", "pi" },
  { "e", 0, op_e, "Constants", "-- e", "push Euler's number", "e" },
  { "gravity", 0, op_gravity, "Constants", "-- g", "standard gravity, 9.80665 m/s^2", "gravity" },
  { "inf", 0, op_inf, "Constants", "-- +∞", "positive infinity", "inf" },
  { "nan", 0, op_nan, "Constants", "-- NaN", "not-a-number", "nan" },
  /* ---- Logic ---- */
  { "eq", 2, op_eq, "Logic", "a b -- flag", "1 if a equals b, else 0; numbers, strings, or elementwise for matrices", "2 2 eq" },
  { "neq", 2, op_neq, "Logic", "a b -- flag", "1 if a differs from b; numbers, strings, or elementwise for matrices", "2 3 neq" },
  { "lt", 2, op_lt, "Logic", "a b -- flag", "1 if a < b (complex numbers compare by magnitude); elementwise for matrices", "2 3 lt" },
  { "leq", 2, op_leq, "Logic", "a b -- flag", "1 if a <= b; elementwise for matrices", "2 3 leq" },
  { "gt", 2, op_gt, "Logic", "a b -- flag", "1 if a > b; elementwise for matrices", "3 2 gt" },
  { "geq", 2, op_geq, "Logic", "a b -- flag", "1 if a >= b; elementwise for matrices", "3 2 geq" },
  { "and", 2, op_and, "Logic", "a b -- flag", "logical and (0 is false, anything else true)", "1 0 and" },
  { "or", 2, op_or, "Logic", "a b -- flag", "logical or", "1 0 or" },
  { "not", 1, op_not, "Logic", "a -- flag", "logical not", "0 not" },
  /* ---- Stack ---- */
  { "dup", 1, op_dup, "Stack", "x -- x x", "duplicate top of stack", "5 dup" },
  { "drop", 1, op_drop, "Stack", "x --", "drop the top stack element", "1 2 drop" },
  { "swap", 2, op_swap, "Stack", "a b -- b a", "swap top two elements", "1 2 swap" },
  { "over", 2, op_over, "Stack", "a b -- a b a", "copy second item to top", "1 2 over" },
  { "nip", 2, op_nip, "Stack", "a b -- b", "drop second-from-top element (keep top)", "1 2 nip" },
  { "tuck", 2, op_tuck, "Stack", "a b -- b a b", "duplicate second item and tuck below top", "1 2 tuck" },
  { "roll", 1, op_roll_n, "Stack", "... n -- ...", "move the item at depth n to the top (1 roll = swap, 2 roll = rot)", "1 2 3 2 roll" },
  { "pick", 1, op_pick, "Stack", "... n -- ... v", "copy the item at depth n to the top (0 pick = dup)", "1 2 3 2 pick" },
  { "depth", 0, op_depth, "Stack", "-- n", "number of items on the stack", "depth" },
  { "clst", 0, op_clst, "Stack", "... --", "clear the stack", "clst" },
  { "savestack", 0, op_savestack, "Stack", "--", "save the whole stack to stack_backup.dat in the config directory", "savestack" },
  { "loadstack", 0, op_loadstack, "Stack", "-- ...", "push the stack saved by savestack", "loadstack" },
  /* ---- Display ---- */
  { "print", 0, op_print, "Display", "x -- x", "print the top of the stack (a matrix in full)", "42 print" },
  { "pm", 1, op_pm, "Display", "A -- A", "print the matrix on top of the stack in full", "[2 2 $ 1 2 3 4] pm" },
  { "ps", 0, op_ps, "Display", "--", "print the whole stack", "ps" },
  { "setprec", 1, op_setprec, "Display", "n --", "digits after the decimal point (fixed) or significant digits (scientific), 0-20", "10 setprec" },
  { "sfs", 0, op_sfs, "Display", "--", "toggle between fixed-point and scientific display", "sfs" },
  { "labels", 0, op_labels, "Display", "--", "toggle the names beside results in the stack listing: after a command that leaves several things (x y ttest2 leaves tstat df p) the listing at the prompt shows which is which, until the next line; remembered in config.txt", "labels" },
  { "skin", 1, op_skin, "Display", "\"name\" --", "draw the stack like a classic calculator: plain (MM-41's own listing), hp41 (twelve-character LCD with annunciators), hp12c (seven-segment display), hp48 (the 48's screen), hp48px (the same as a dot matrix); only the stack listing changes; remembered in config.txt (at the prompt: skin hp41)", "\"plain\" skin" },
  /* ---- Words ---- */
  { "listwords", 0, op_listwords, "Words", "--", "list the user-defined words", "listwords" },
  { "listmacros", 0, op_listmacros, "Words", "--", "list the words of the loaded word modules", "listmacros" },
  { "loadwords", 0, op_loadwords, "Words", "--", "load the words saved in user_words.txt (also done at startup)", "loadwords" },
  { "savewords", 0, op_savewords, "Words", "--", "save all user-defined words to user_words.txt in the config directory", "savewords" },
  { "delword", 1, op_delword, "Words", "\"name\" --", "delete a word of yours, by its name or by its number from listwords", "\"sq\" delword" },
  { "clrwords", 0, op_clrwords, "Words", "--", "delete all user-defined words", "clrwords" },
  { "use", 1, op_use, "Words", "\"name\" --", "load a word module: modules/name.mm in the config directory, or a path; `use name` alone on a line is the same", "\"const\" use" },
  { "unuse", 1, op_unuse, "Words", "\"name\" --", "unload a word module and its words", "\"finance\" unuse" },
  { "load", 1, op_load, "Session", "\"file.so\" --", "load a compiled module (a shared object exporting mm41_module); stays loaded", "\"hello.so\" load" },
  /* ---- Session ---- */
  { "eval", 1, op_eval, "Session", "s --", "evaluate the string s as a line of input", "\"1 2 +\" eval" },
  { "batch", 1, op_batch, "Session", "s --", "run the lines of file s as input", "\"calc.txt\" batch" },
  { "help", 0, op_help, "Session", "--", "print the quick-start help screen", "help" },
  { ".", 1, op_dot, "Session", "x --", "print the top of the stack plainly and drop it: a number as a number, a string without quotes, a matrix as rows of numbers; what a script pipes on", "2 3 + ." },
  { "exit", 1, op_exit, "Session", "n --", "end a script with exit status n (0 to 255); at the prompt, quits", "0 exit" },
  { "env", 1, op_env, "Session", "\"name\" -- \"value\"", "the value of an environment variable; an error if it is not set", "\"HOME\" env" },
  { "tutor", 0, op_tutor, "Session", "--", "the tutorial: a book of lessons you type along with; shows a passage and a line to type, checks the stack, moves on (skip, back, again, q leaves; progress is kept in config.txt). tutor <n> or tutor <title> opens a chapter, tutor list the chapters, tutor reset forgets the progress", "tutor" },
  { "examples", 0, op_examples, "Session", "--", "the tutorial as a cookbook: examples lists the chapters, examples <n> or examples <title> prints one with every line and its result (examples all: the whole book)", "examples" },
  { "view", 0, op_view, "Session", "x -- x", "show the top of the stack in full: a matrix as a table with its rows and columns numbered (from 0, as get_aij counts), in the display format (setprec, sfs), through the pager when it is taller or wider than the screen (less scrolls sideways and holds the numbering in place). At the prompt, view regs shows the registers and view words the words", "[1 2; 3 4] view" },
  { "edit", 0, op_edit, "Session", "M -- M'", "the matrix on top of the stack in your editor ($VISUAL, $EDITOR; vi at a terminal if neither is set) as a text table, one row per line: change numbers, add or delete rows and columns, save and quit to put it back. At the prompt: edit new starts a matrix from nothing, edit regs opens the registers, edit words all your words, edit <name> one word (new or old). A text that cannot be read back changes nothing and is kept", "edit" },
  { "editnew", 0, op_editnew, "Session", "-- M", "a new matrix typed in your editor, one row per line (at the prompt: edit new)", "editnew" },
  { "editwords", 0, op_editwords, "Words", "--", "all your words in your editor, one per line, name then body; saving and quitting defines them (at the prompt: edit words). A text with a word that does not compile changes nothing and is kept", "editwords" },
  { "editword", 1, op_editword, "Words", "\"name\" --", "one word in your editor, new or old; a module's word becomes a word of your own that takes its place (at the prompt: edit <name>)", "\"hyp\" editword" },
  { "manual", 0, op_manual, "Session", "--", "open the user manual in the pager ($PAGER, less or more); at the prompt, manual <chapter>, manual 9.3 or manual <word> opens it there (n for the next match, q to return)", "manual" },
  { "usage", 1, op_usage, "Session", "\"name\" --", "show the stack picture, description and example of a command, or a word's definition", "\"sin\" usage" },
  { "listfcns", 0, op_listfcns, "Session", "--", "list all commands by category", "listfcns" },
  { "clrhist", 0, op_clrhist, "Session", "--", "clear the readline history", "clrhist" },
  { "modules", 0, op_modules, "Session", "--", "list the loaded modules with their versions", "modules" },
};

const Module mm41_mod_core = {
  "core", MM41_VERSION, "arithmetic, functions, logic, the stack, words and the session",
  core_table, (int)(sizeof core_table / sizeof core_table[0]), NULL, NULL, 0
};

int find_op(const char *name) {
  for (int i = 0; i < n_ops; i++)
    if (strcmp(ops[i].name, name) == 0) return i;
  return -1;
}

int call_op(Stack *stack, int idx) {
  const Op *op = &ops[idx];
  if (stack->top + 1 < op->nargs)
    return mm_error("%s: needs %d item%s on the stack (%s)", op->name, op->nargs,
                    op->nargs == 1 ? "" : "s", op->effect);
  /* what it left may be named in the listing that follows (labels.h) */
  const Op *table = ops;
  long errors_before = error_count;
  int rc = op->fn(stack);
  if (ops != table) labels_reset();                /* the command changed the command table itself */
  else if (error_count == errors_before) labels_note(idx, stack);
  return rc;
}

/* Listings are grouped by module, then by the category each command declares. */
static int categories_of(const Module *m, const char **out, int max) {
  int n = 0, base = module_first_op(m);
  for (int i = base; i < base + m->n_ops; i++) {
    int seen = 0;
    for (int k = 0; k < n; k++) if (strcmp(out[k], ops[i].cat) == 0) { seen = 1; break; }
    if (!seen && n < max) out[n++] = ops[i].cat;
  }
  return n;
}

void list_ops_by_category(void) {
  for (int mi = 0; mi < modules_count(); mi++) {
    const Module *m = module_at(mi);
    const char *cats[32];
    int nc = categories_of(m, cats, 32), base = module_first_op(m);
    printf("[%s %s]\n", m->name, m->version);
    for (int c = 0; c < nc; c++) {
      printf("  %-18s", cats[c]);
      int col = 20;
      for (int i = base; i < base + m->n_ops; i++) {
        if (strcmp(ops[i].cat, cats[c]) != 0) continue;
        int l = (int)strlen(ops[i].name) + 1;
        if (col + l > 78) { printf("\n  %-18s", ""); col = 20; }
        printf(" %s", ops[i].name);
        col += l;
      }
      printf("\n");
    }
  }
  printf("'\"name\" usage' describes one command; user words: listwords; modules: modules.\n");
}

static void md(const char *s) {
  for (; *s; s++) { if (*s == '|') fputs("\\|", stdout); else putchar(*s); }
}

/* LaTeX: everything goes inside \texttt{} with the special characters escaped. */
static void tex(const char *s) {
  for (; *s; s++) {
    switch (*s) {
    case '\\': fputs("\\textbackslash{}", stdout); break;
    case '{': fputs("\\{", stdout); break;
    case '}': fputs("\\}", stdout); break;
    case '$': case '&': case '%': case '#': case '_': printf("\\%c", *s); break;
    case '^': fputs("\\^{}", stdout); break;
    case '~': fputs("\\~{}", stdout); break;
    case '|': fputs("\\textbar{}", stdout); break;
    case '<': fputs("\\textless{}", stdout); break;
    case '>': fputs("\\textgreater{}", stdout); break;
    case '"': fputs("\\textquotedbl{}", stdout); break;
    case '\'': fputs("\\textquotesingle{}", stdout); break;
    case '-': fputs("-{}", stdout); break;        /* no ligatures: -- stays -- */
    default: putchar(*s);
    }
  }
}

void print_ops_latex(void) {
  printf("%% Generated by mm41 --commands-tex from the dispatch table; do not edit by hand.\n");
  for (int mi = 0; mi < modules_count(); mi++) {
   const Module *m = module_at(mi);
   const char *cats[32];
   int nc = categories_of(m, cats, 32), base = module_first_op(m);
   printf("\\subsection*{Module \\texttt{%s} %s --- %s}\n", m->name, m->version, m->summary ? m->summary : "");
   for (int c = 0; c < nc; c++) {
    printf("\\subsubsection*{%s}\n", cats[c]);
    printf("\\begin{longtable}{@{}>{\\raggedright\\arraybackslash}p{0.12\\textwidth}>{\\raggedright\\arraybackslash}p{0.19\\textwidth}>{\\raggedright\\arraybackslash}p{0.36\\textwidth}>{\\raggedright\\arraybackslash}p{0.23\\textwidth}@{}}\n");
    printf("\\toprule \\textbf{Command} & \\textbf{Stack} & \\textbf{Description} & \\textbf{Example}\\\\ \\midrule \\endfirsthead\n");
    printf("\\toprule \\textbf{Command} & \\textbf{Stack} & \\textbf{Description} & \\textbf{Example}\\\\ \\midrule \\endhead\n");
    printf("\\bottomrule \\endlastfoot\n");
    for (int i = base; i < base + m->n_ops; i++) {
      if (strcmp(ops[i].cat, cats[c]) != 0) continue;
      printf("\\texttt{"); tex(ops[i].name); printf("} & ");
      if (ops[i].effect[0]) { printf("\\texttt{"); tex(ops[i].effect); printf("}"); }
      printf(" & "); tex(ops[i].help); printf(" & ");
      if (ops[i].example[0]) { printf("\\texttt{"); tex(ops[i].example); printf("}"); }
      printf("\\\\\n");
    }
    printf("\\end{longtable}\n\n");
   }
  }
}

void print_ops_markdown(void) {
  printf("# MM-41 command reference\n\n");
  printf("Generated by `mm41 --commands` from the dispatch table; do not edit by hand.\n");
  printf("Stack pictures read deepest-first: `y x -- y+x` consumes Y and X and leaves the sum in X.\n");
  for (int mi = 0; mi < modules_count(); mi++) {
   const Module *m = module_at(mi);
   const char *cats[32];
   int nc = categories_of(m, cats, 32), base = module_first_op(m);
   printf("\n# Module `%s` %s — %s\n", m->name, m->version, m->summary ? m->summary : "");
   for (int c = 0; c < nc; c++) {
    printf("\n## %s\n\n| Command | Stack | Description | Example |\n|---|---|---|---|\n", cats[c]);
    for (int i = base; i < base + m->n_ops; i++) {
      if (strcmp(ops[i].cat, cats[c]) != 0) continue;
      printf("| `"); md(ops[i].name); printf("` | ");
      if (ops[i].effect[0]) { printf("`"); md(ops[i].effect); printf("`"); }
      printf(" | "); md(ops[i].help); printf(" | ");
      if (ops[i].example[0]) { printf("`"); md(ops[i].example); printf("`"); }
      printf(" |\n");
    }
   }
  }
}
