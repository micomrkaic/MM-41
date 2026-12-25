/*
 * This file is part of MM-41
 *
 * MM-41 is free software: you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option) any later
 * version. See <https://www.gnu.org/licenses/>.
 */

/* The stat module: the HP-41 Stat Pac and the Advantage Pac's curve
 * fitting, on vectors and matrices. A vector is a real matrix with one row
 * or one column. Fits return the coefficients and R² as a row vector;
 * `ols` is multiple regression with an intercept added for you. The tests
 * (t, chi-square, one-way analysis of variance) leave the statistic, its
 * degrees of freedom and the two-sided p, the p on top. The
 * distribution words give the CDF and its inverse for t, chi-square, F,
 * binomial and Poisson (the normal is in the special module: ncdf, nquant). */

#include "module.h"
#include "errors.h"
#include "ops.h"
#include "stack.h"
#include <gsl/gsl_cdf.h>
#include <gsl/gsl_fit.h>
#include <gsl/gsl_multifit.h>
#include <gsl/gsl_randist.h>
#include <gsl/gsl_sort.h>
#include <gsl/gsl_statistics.h>
#include <gsl/gsl_matrix.h>
#include <gsl/gsl_vector.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- vectors on the stack ---- */

static int is_vector(const stack_element *e) {
  return e->type == TYPE_MATRIX_REAL && (e->matrix_real->size1 == 1 || e->matrix_real->size2 == 1);
}

/* Copy the vector at depth into a fresh array; the caller frees it. */
static int vector_at(const Stack *s, int depth, const char *what, double **out, size_t *n) {
  const stack_element *e = &s->items[s->top - depth];
  if (!is_vector(e)) return mm_error("%s: needs a real vector (an N x 1 or 1 x N matrix)", what);
  const gsl_matrix *m = e->matrix_real;
  size_t N = m->size1 * m->size2;
  double *v = malloc(N * sizeof *v);
  if (!v) return mm_error("%s: out of memory", what);
  for (size_t i = 0; i < N; i++) v[i] = m->size2 == 1 ? gsl_matrix_get(m, i, 0) : gsl_matrix_get(m, 0, i);
  *out = v; *n = N;
  return 0;
}

static void drop_n(Stack *s, int n) {
  while (n-- > 0) { stack_element e = pop(s); stack_element_free(&e); }
}

static int push_row(Stack *s, const double *v, size_t n) {
  gsl_matrix *m = gsl_matrix_alloc(1, n);
  if (!m) return mm_error("out of memory");
  for (size_t i = 0; i < n; i++) gsl_matrix_set(m, 0, i, v[i]);
  push_matrix_real(s, m);
  return 0;
}

static int push_col(Stack *s, const double *v, size_t n) {
  gsl_matrix *m = gsl_matrix_alloc(n, 1);
  if (!m) return mm_error("out of memory");
  for (size_t i = 0; i < n; i++) gsl_matrix_set(m, i, 0, v[i]);
  push_matrix_real(s, m);
  return 0;
}

/* ---- descriptive statistics: v -- x ---- */

typedef double (*vfn)(const double *, size_t);
static int reduce(Stack *s, const char *what, size_t min_n, vfn f) {
  double *v; size_t n;
  if (vector_at(s, 0, what, &v, &n) != 0) return -1;
  if (n < min_n) { free(v); return mm_error("%s: needs at least %zu values", what, min_n); }
  double r = f(v, n);
  free(v);
  drop_n(s, 1);
  push_real(s, r);
  return 0;
}

static double f_mean(const double *v, size_t n)   { return gsl_stats_mean(v, 1, n); }
static double f_sd(const double *v, size_t n)     { return gsl_stats_sd(v, 1, n); }
static double f_sem(const double *v, size_t n)    { return gsl_stats_sd(v, 1, n) / sqrt((double)n); }
static double f_skew(const double *v, size_t n)   { return gsl_stats_skew(v, 1, n); }
static double f_kurt(const double *v, size_t n)   { return gsl_stats_kurtosis(v, 1, n); }
static double f_median(const double *v, size_t n) {
  double *c = xmalloc(n * sizeof *c);
  memcpy(c, v, n * sizeof *c);
  gsl_sort(c, 1, n);
  double r = gsl_stats_median_from_sorted_data(c, 1, n);
  free(c);
  return r;
}

static int op_mean(Stack *s)   { return reduce(s, "mean", 1, f_mean); }
static int op_sd(Stack *s)     { return reduce(s, "sd", 2, f_sd); }
static int op_sem(Stack *s)    { return reduce(s, "sem", 2, f_sem); }
static int op_median(Stack *s) { return reduce(s, "median", 1, f_median); }
static int op_skew(Stack *s)   { return reduce(s, "skew", 3, f_skew); }
static int op_kurt(Stack *s)   { return reduce(s, "kurt", 4, f_kurt); }

/* v p -- q */
static int op_quantile(Stack *s) {
  double p;
  stack_coerce_real(s, 0);
  if (s->items[s->top].type != TYPE_REAL) return mm_error("quantile: needs a vector and a probability");
  p = s->items[s->top].real;
  if (!(p >= 0 && p <= 1)) return mm_error("quantile: the probability must be in [0, 1]");
  double *v; size_t n;
  if (vector_at(s, 1, "quantile", &v, &n) != 0) return -1;
  gsl_sort(v, 1, n);
  double q = gsl_stats_quantile_from_sorted_data(v, 1, n, p);
  free(v);
  drop_n(s, 2);
  push_real(s, q);
  return 0;
}

/* x y -- r (two vectors of the same length) */
static int two_vectors(Stack *s, const char *what, double **x, double **y, size_t *n) {
  size_t nx, ny;
  if (vector_at(s, 1, what, x, &nx) != 0) return -1;
  if (vector_at(s, 0, what, y, &ny) != 0) { free(*x); return -1; }
  if (nx != ny) { free(*x); free(*y); return mm_error("%s: the vectors have %zu and %zu elements", what, nx, ny); }
  *n = nx;
  return 0;
}

static int op_cov(Stack *s) {
  double *x, *y; size_t n;
  if (two_vectors(s, "cov", &x, &y, &n) != 0) return -1;
  if (n < 2) { free(x); free(y); return mm_error("cov: needs at least 2 pairs"); }
  double r = gsl_stats_covariance(x, 1, y, 1, n);
  free(x); free(y); drop_n(s, 2); push_real(s, r);
  return 0;
}

static int op_corr(Stack *s) {
  double *x, *y; size_t n;
  if (two_vectors(s, "corr", &x, &y, &n) != 0) return -1;
  if (n < 2) { free(x); free(y); return mm_error("corr: needs at least 2 pairs"); }
  double r = gsl_stats_correlation(x, 1, y, 1, n);
  free(x); free(y); drop_n(s, 2); push_real(s, r);
  return 0;
}

/* v n -- v2 : trailing moving average, n values; the first n-1 are nan-free partial means */
static int op_movavg(Stack *s) {
  double w;
  if (pop_real_arg(s, "movavg", &w) != 0) return -1;
  if (!whole_in(w, 1, 1e9)) { push_real(s, w); return mm_error("movavg: the window must be a whole number >= 1"); }
  double *v; size_t n;
  if (vector_at(s, 0, "movavg", &v, &n) != 0) { push_real(s, w); return -1; }
  size_t k = (size_t)w;
  double *r = xmalloc(n * sizeof *r);
  double sum = 0;
  for (size_t i = 0; i < n; i++) {
    sum += v[i];
    if (i >= k) sum -= v[i - k];
    r[i] = sum / (double)(i + 1 < k ? i + 1 : k);
  }
  free(v);
  drop_n(s, 1);
  int rc = push_col(s, r, n);
  free(r);
  return rc;
}

/* v k -- M : histogram with k equal bins over [min, max]: columns centre, count */
static int op_hist(Stack *s) {
  double kd;
  if (pop_real_arg(s, "hist", &kd) != 0) return -1;
  if (!whole_in(kd, 1, 100000)) { push_real(s, kd); return mm_error("hist: the number of bins must be a whole number >= 1"); }
  double *v; size_t n;
  if (vector_at(s, 0, "hist", &v, &n) != 0) { push_real(s, kd); return -1; }
  size_t k = (size_t)kd;
  double lo = gsl_stats_min(v, 1, n), hi = gsl_stats_max(v, 1, n);
  if (hi == lo) hi = lo + 1;
  gsl_matrix *m = gsl_matrix_calloc(k, 2);
  double width = (hi - lo) / (double)k;
  for (size_t b = 0; b < k; b++) gsl_matrix_set(m, b, 0, lo + ((double)b + 0.5) * width);
  for (size_t i = 0; i < n; i++) {
    double q = (v[i] - lo) / width;                  /* nan for a nan in the data, or when the range is infinite */
    if (!(q >= 0)) continue;
    size_t b = q >= (double)k ? k - 1 : (size_t)q;
    gsl_matrix_set(m, b, 1, gsl_matrix_get(m, b, 1) + 1);
  }
  free(v);
  drop_n(s, 1);
  push_matrix_real(s, m);
  return 0;
}

/* ---- curve fitting: x y -- [a b r2] ---- */

/* Fit y' = a' + b' x' on transformed data; the transform is what the Advantage
   Pac's curve fit did: linear, exponential (ln y), logarithmic (ln x),
   power (ln x, ln y). R² is reported on the transformed scale. */
typedef enum { FIT_LIN, FIT_EXP, FIT_LOG, FIT_POW } FitKind;

static int fit(Stack *s, const char *what, FitKind kind) {
  double *x, *y; size_t n;
  if (two_vectors(s, what, &x, &y, &n) != 0) return -1;
  if (n < 2) { free(x); free(y); return mm_error("%s: needs at least 2 points", what); }
  for (size_t i = 0; i < n; i++) {
    if ((kind == FIT_LOG || kind == FIT_POW) && x[i] <= 0) { free(x); free(y); return mm_error("%s: x must be positive", what); }
    if ((kind == FIT_EXP || kind == FIT_POW) && y[i] <= 0) { free(x); free(y); return mm_error("%s: y must be positive", what); }
    if (kind == FIT_LOG || kind == FIT_POW) x[i] = log(x[i]);
    if (kind == FIT_EXP || kind == FIT_POW) y[i] = log(y[i]);
  }
  double c0, c1, cov00, cov01, cov11, sumsq;
  gsl_fit_linear(x, 1, y, 1, n, &c0, &c1, &cov00, &cov01, &cov11, &sumsq);
  double tss = gsl_stats_tss(y, 1, n);
  double r2 = tss > 0 ? 1.0 - sumsq / tss : 1.0;
  free(x); free(y);
  if (kind == FIT_EXP || kind == FIT_POW) c0 = exp(c0);      /* a = e^{a'} */
  double out[3] = { c0, c1, r2 };
  drop_n(s, 2);
  return push_row(s, out, 3);
}

static int op_linfit(Stack *s) { return fit(s, "linfit", FIT_LIN); }
static int op_expfit(Stack *s) { return fit(s, "expfit", FIT_EXP); }
static int op_logfit(Stack *s) { return fit(s, "logfit", FIT_LOG); }
static int op_powfit(Stack *s) { return fit(s, "powfit", FIT_POW); }

/* ---- multiple regression: X y -- beta  /  X y -- M r2 ---- */

/* X: N x k real matrix of regressors (an intercept column is added first),
   y: a vector of N. */
static int ols_core(Stack *s, const char *what, gsl_vector **beta_out, gsl_matrix **cov_out, double *r2, size_t *N, size_t *k) {
  const stack_element *ex = &s->items[s->top - 1];
  if (ex->type != TYPE_MATRIX_REAL) return mm_error("%s: needs the regressor matrix X (N x k) and the vector y", what);
  double *y; size_t n;
  if (vector_at(s, 0, what, &y, &n) != 0) return -1;
  const gsl_matrix *X = ex->matrix_real;
  size_t p = X->size2 + 1;
  if (X->size1 != n) { free(y); return mm_error("%s: X has %zu rows but y has %zu values", what, X->size1, n); }
  if (n <= p) { free(y); return mm_error("%s: needs more observations (%zu) than coefficients (%zu)", what, n, p); }
  gsl_matrix *Xi = gsl_matrix_alloc(n, p);
  for (size_t i = 0; i < n; i++) {
    gsl_matrix_set(Xi, i, 0, 1.0);
    for (size_t j = 1; j < p; j++) gsl_matrix_set(Xi, i, j, gsl_matrix_get(X, i, j - 1));
  }
  gsl_vector_view yv = gsl_vector_view_array(y, n);
  gsl_vector *beta = gsl_vector_alloc(p);
  gsl_matrix *cov = gsl_matrix_alloc(p, p);
  gsl_multifit_linear_workspace *ws = gsl_multifit_linear_alloc(n, p);
  double chisq;
  int st = gsl_multifit_linear(Xi, &yv.vector, beta, cov, &chisq, ws);
  gsl_multifit_linear_free(ws);
  gsl_matrix_free(Xi);
  double tss = gsl_stats_tss(y, 1, n);
  free(y);
  if (st != 0) { gsl_vector_free(beta); gsl_matrix_free(cov); return mm_error("%s: the regression is singular", what); }
  /* gsl's covariance assumes unit error variance; scale by s^2 = RSS/(N-p) */
  double s2 = chisq / (double)(n - p);
  gsl_matrix_scale(cov, s2);
  *r2 = tss > 0 ? 1.0 - chisq / tss : 1.0;
  *beta_out = beta; *cov_out = cov; *N = n; *k = p;
  return 0;
}

static int op_ols(Stack *s) {
  gsl_vector *beta; gsl_matrix *cov; double r2; size_t N, k;
  if (ols_core(s, "ols", &beta, &cov, &r2, &N, &k) != 0) return -1;
  gsl_matrix *out = gsl_matrix_alloc(k, 1);
  for (size_t j = 0; j < k; j++) gsl_matrix_set(out, j, 0, gsl_vector_get(beta, j));
  gsl_vector_free(beta); gsl_matrix_free(cov);
  drop_n(s, 2);
  push_matrix_real(s, out);
  return 0;
}

/* columns: coefficient, standard error, t, two-sided p */
static int op_olstab(Stack *s) {
  gsl_vector *beta; gsl_matrix *cov; double r2; size_t N, k;
  if (ols_core(s, "olstab", &beta, &cov, &r2, &N, &k) != 0) return -1;
  gsl_matrix *out = gsl_matrix_alloc(k, 4);
  double df = (double)(N - k);
  for (size_t j = 0; j < k; j++) {
    double b = gsl_vector_get(beta, j), se = sqrt(gsl_matrix_get(cov, j, j));
    double t = se > 0 ? b / se : 0.0;
    double pval = se > 0 ? 2.0 * gsl_cdf_tdist_Q(fabs(t), df) : 0.0;
    gsl_matrix_set(out, j, 0, b); gsl_matrix_set(out, j, 1, se);
    gsl_matrix_set(out, j, 2, t); gsl_matrix_set(out, j, 3, pval);
  }
  gsl_vector_free(beta); gsl_matrix_free(cov);
  drop_n(s, 2);
  push_matrix_real(s, out);
  push_real(s, r2);
  return 0;
}

/* ---- distributions ---- */

static int two_args(Stack *s, const char *what, double *a, double *b) { return pop_two_reals(s, what, a, b); }

static int three_args(Stack *s, const char *what, double *a, double *b, double *c) {
  for (int d = 0; d < 3; d++) {
    stack_coerce_real(s, d);
    if (s->items[s->top - d].type != TYPE_REAL) return mm_error("%s: needs three real numbers", what);
  }
  *a = s->items[s->top - 2].real; *b = s->items[s->top - 1].real; *c = s->items[s->top].real;
  pop(s); pop(s); pop(s);
  return 0;
}

static int whole(const char *what, const char *which, double v, double lo) {
  if (!whole_in(v, lo, 4294967295.0)) return mm_error("%s: %s must be a whole number >= %g", what, which, lo);   /* they become unsigned ints */
  return 0;
}

static int prob_ok(const char *what, double p) {
  if (!(p > 0 && p < 1)) return mm_error("%s: the probability must be strictly between 0 and 1", what);
  return 0;
}

/* x df tcdf, p df tinv */
static int op_tcdf(Stack *s) {
  double x, df; if (two_args(s, "tcdf", &x, &df) != 0) return -1;
  if (!(df > 0 && df < 1e15)) { push_real(s, x); push_real(s, df); return mm_error("tcdf: df must be positive"); }
  push_real(s, gsl_cdf_tdist_P(x, df)); return 0;
}
static int op_tinv(Stack *s) {
  double p, df; if (two_args(s, "tinv", &p, &df) != 0) return -1;
  if (prob_ok("tinv", p) != 0 || !(df > 0 && df < 1e15)) { push_real(s, p); push_real(s, df); return !(df > 0 && df < 1e15) ? mm_error("tinv: df must be positive") : -1; }
  push_real(s, gsl_cdf_tdist_Pinv(p, df)); return 0;
}
static int op_chi2cdf(Stack *s) {
  double x, df; if (two_args(s, "chi2cdf", &x, &df) != 0) return -1;
  if (!(df > 0 && df < 1e15) || x < 0) { push_real(s, x); push_real(s, df); return mm_error("chi2cdf: needs x >= 0 and df > 0"); }
  push_real(s, gsl_cdf_chisq_P(x, df)); return 0;
}
static int op_chi2inv(Stack *s) {
  double p, df; if (two_args(s, "chi2inv", &p, &df) != 0) return -1;
  if (prob_ok("chi2inv", p) != 0 || !(df > 0 && df < 1e15)) { push_real(s, p); push_real(s, df); return !(df > 0 && df < 1e15) ? mm_error("chi2inv: df must be positive") : -1; }
  push_real(s, gsl_cdf_chisq_Pinv(p, df)); return 0;
}
static int op_fcdf(Stack *s) {
  double x, d1, d2; if (three_args(s, "fcdf", &x, &d1, &d2) != 0) return -1;
  if (x < 0 || !(d1 > 0 && d1 < 1e15) || !(d2 > 0 && d2 < 1e15)) { push_real(s, x); push_real(s, d1); push_real(s, d2); return mm_error("fcdf: needs x >= 0 and positive degrees of freedom"); }
  push_real(s, gsl_cdf_fdist_P(x, d1, d2)); return 0;
}
static int op_finv(Stack *s) {
  double p, d1, d2; if (three_args(s, "finv", &p, &d1, &d2) != 0) return -1;
  if (prob_ok("finv", p) != 0 || !(d1 > 0 && d1 < 1e15) || !(d2 > 0 && d2 < 1e15)) { push_real(s, p); push_real(s, d1); push_real(s, d2); return (!(d1 > 0 && d1 < 1e15) || !(d2 > 0 && d2 < 1e15)) ? mm_error("finv: degrees of freedom must be positive") : -1; }
  push_real(s, gsl_cdf_fdist_Pinv(p, d1, d2)); return 0;
}
/* k n p binompdf / binomcdf */
static int binom(Stack *s, const char *what, int cdf) {
  double k, n, p; if (three_args(s, what, &k, &n, &p) != 0) return -1;
  if (whole(what, "k", k, 0) != 0 || whole(what, "n", n, 0) != 0 || !(p >= 0 && p <= 1)) {
    push_real(s, k); push_real(s, n); push_real(s, p);
    return (p >= 0 && p <= 1) ? -1 : mm_error("%s: p must be in [0, 1]", what);
  }
  push_real(s, cdf ? gsl_cdf_binomial_P((unsigned)k, p, (unsigned)n) : gsl_ran_binomial_pdf((unsigned)k, p, (unsigned)n));
  return 0;
}
static int op_binompdf(Stack *s) { return binom(s, "binompdf", 0); }
static int op_binomcdf(Stack *s) { return binom(s, "binomcdf", 1); }
/* k mu poispdf / poiscdf */
static int pois(Stack *s, const char *what, int cdf) {
  double k, mu; if (two_args(s, what, &k, &mu) != 0) return -1;
  if (whole(what, "k", k, 0) != 0 || mu <= 0) { push_real(s, k); push_real(s, mu); return mu <= 0 ? mm_error("%s: the mean must be positive", what) : -1; }
  push_real(s, cdf ? gsl_cdf_poisson_P((unsigned)k, mu) : gsl_ran_poisson_pdf((unsigned)k, mu));
  return 0;
}
static int op_poispdf(Stack *s) { return pois(s, "poispdf", 0); }
static int op_poiscdf(Stack *s) { return pois(s, "poiscdf", 1); }

/* ---- tests: the Stat Pac's t statistics, chi-square, analysis of variance ----
 *
 * A test leaves its statistic, the degrees of freedom and the two-sided p,
 * the p on top (as logrank does in the survival module). */

static int all_finite(const char *what, const double *v, size_t n) {
  for (size_t i = 0; i < n; i++)
    if (!isfinite(v[i])) return mm_error("%s: value %zu is not a finite number", what, i);
  return 0;
}

static int push_t(Stack *s, int drop, double t, double df) {
  drop_n(s, drop);
  push_real(s, t);
  push_real(s, df);
  push_real(s, 2.0 * gsl_cdf_tdist_Q(fabs(t), df));
  return 0;
}

/* One sample of n differences or values against a mean. */
static int t_one(Stack *s, const char *what, int drop, const double *v, size_t n, double mu) {
  if (n < 2) return mm_error("%s: needs at least 2 values", what);
  double sd = gsl_stats_sd(v, 1, n);
  if (!(sd > 0)) return mm_error("%s: the values do not vary, so there is nothing to test against", what);
  double t = (gsl_stats_mean(v, 1, n) - mu) / (sd / sqrt((double)n));
  return push_t(s, drop, t, (double)(n - 1));
}

/* v mu -- t df p */
static int op_ttest(Stack *s) {
  stack_coerce_real(s, 0);
  if (s->items[s->top].type != TYPE_REAL) return mm_error("ttest: needs a vector and the mean to test it against: v mu ttest");
  double mu = s->items[s->top].real;
  if (!isfinite(mu)) return mm_error("ttest: the mean is not a finite number");
  double *v; size_t n;
  if (vector_at(s, 1, "ttest", &v, &n) != 0) return -1;
  int rc = all_finite("ttest", v, n);
  if (rc == 0) rc = t_one(s, "ttest", 2, v, n, mu);
  free(v);
  return rc;
}

/* x y -- t df p: the paired test is a one-sample test on the differences */
static int op_ttestpair(Stack *s) {
  double *x, *y; size_t n;
  if (two_vectors(s, "ttestpair", &x, &y, &n) != 0) return -1;
  int rc = all_finite("ttestpair", x, n);
  if (rc == 0) rc = all_finite("ttestpair", y, n);
  if (rc == 0) {
    for (size_t i = 0; i < n; i++) x[i] -= y[i];
    rc = t_one(s, "ttestpair", 2, x, n, 0.0);
  }
  free(x); free(y);
  return rc;
}

/* x y -- t df p: two independent samples. Welch's test makes no assumption
   about the variances; `pooled` is the classical test with one variance
   for both, the one the Stat Pac computed. */
static int t_two(Stack *s, const char *what, int pooled) {
  double *x, *y; size_t nx, ny;
  if (vector_at(s, 1, what, &x, &nx) != 0) return -1;
  if (vector_at(s, 0, what, &y, &ny) != 0) { free(x); return -1; }
  int rc = 0;
  if (nx < 2 || ny < 2) rc = mm_error("%s: each sample needs at least 2 values", what);
  if (rc == 0) rc = all_finite(what, x, nx);
  if (rc == 0) rc = all_finite(what, y, ny);
  if (rc == 0) {
    double mx = gsl_stats_mean(x, 1, nx), my = gsl_stats_mean(y, 1, ny);
    double vx = gsl_stats_variance(x, 1, nx), vy = gsl_stats_variance(y, 1, ny);
    double a = (double)nx, b = (double)ny, t, df;
    if (!(vx + vy > 0)) rc = mm_error("%s: neither sample varies, so there is nothing to test against", what);
    else {
      if (pooled) {
        df = a + b - 2.0;
        double sp2 = ((a - 1.0) * vx + (b - 1.0) * vy) / df;
        t = (mx - my) / sqrt(sp2 * (1.0 / a + 1.0 / b));
      } else {
        double ex = vx / a, ey = vy / b;
        t = (mx - my) / sqrt(ex + ey);
        df = (ex + ey) * (ex + ey) / (ex * ex / (a - 1.0) + ey * ey / (b - 1.0));   /* Welch-Satterthwaite */
      }
      rc = push_t(s, 2, t, df);
    }
  }
  free(x); free(y);
  return rc;
}
static int op_ttest2(Stack *s)   { return t_two(s, "ttest2", 0); }
static int op_ttest2eq(Stack *s) { return t_two(s, "ttest2eq", 1); }

static void warn_small_expected(const char *what, double least) {
  if (least < 5.0)
    mm_warn("%s: the smallest expected count is %.3g; below 5 the chi-square approximation is poor", what, least);
}

/* M -- chi2 df p: independence of the rows and columns of a table of counts */
static int op_chi2test(Stack *s) {
  const char *wanted = "a table of counts: a real matrix of at least 2 rows and 2 columns";
  if (stack_top_type(s) != TYPE_MATRIX_REAL) return mm_error("chi2test: needs %s", wanted);
  const gsl_matrix *m = s->items[s->top].matrix_real;
  size_t r = m->size1, c = m->size2;
  if (r < 2 || c < 2) return mm_error("chi2test: needs %s (for one row of counts against expected ones, chi2gof)", wanted);
  double *rs = xcalloc(r, sizeof *rs), *cs = xcalloc(c, sizeof *cs), total = 0.0;
  int rc = 0;
  for (size_t i = 0; i < r && rc == 0; i++)
    for (size_t j = 0; j < c; j++) {
      double x = gsl_matrix_get(m, i, j);
      if (!isfinite(x) || x < 0) { rc = mm_error("chi2test: the count in row %zu, column %zu is not a number of zero or more", i, j); break; }
      rs[i] += x; cs[j] += x; total += x;
    }
  for (size_t i = 0; i < r && rc == 0; i++) if (!(rs[i] > 0)) rc = mm_error("chi2test: row %zu holds no counts", i);
  for (size_t j = 0; j < c && rc == 0; j++) if (!(cs[j] > 0)) rc = mm_error("chi2test: column %zu holds no counts", j);
  if (rc == 0) {
    double chi2 = 0.0, least = INFINITY;
    for (size_t i = 0; i < r; i++)
      for (size_t j = 0; j < c; j++) {
        double e = rs[i] * cs[j] / total, d = gsl_matrix_get(m, i, j) - e;
        chi2 += d * d / e;
        if (e < least) least = e;
      }
    double df = (double)((r - 1) * (c - 1));
    warn_small_expected("chi2test", least);
    drop_n(s, 1);
    push_real(s, chi2); push_real(s, df); push_real(s, gsl_cdf_chisq_Q(chi2, df));
  }
  free(rs); free(cs);
  return rc;
}

/* obs exp -- chi2 df p: goodness of fit. The expected values may be counts
   or proportions or any weights: they are scaled to the observed total. */
static int op_chi2gof(Stack *s) {
  double *o, *e; size_t n;
  if (two_vectors(s, "chi2gof", &o, &e, &n) != 0) return -1;
  int rc = 0;
  double so = 0.0, se = 0.0;
  if (n < 2) rc = mm_error("chi2gof: needs at least 2 classes");
  for (size_t i = 0; i < n && rc == 0; i++) {
    if (!isfinite(o[i]) || o[i] < 0) rc = mm_error("chi2gof: observed count %zu is not a number of zero or more", i);
    else if (!isfinite(e[i]) || !(e[i] > 0)) rc = mm_error("chi2gof: expected value %zu must be positive", i);
    so += o[i]; se += e[i];
  }
  if (rc == 0 && !(so > 0)) rc = mm_error("chi2gof: there are no observations");
  if (rc == 0) {
    double chi2 = 0.0, least = INFINITY;
    for (size_t i = 0; i < n; i++) {
      double ex = e[i] * so / se, d = o[i] - ex;
      chi2 += d * d / ex;
      if (ex < least) least = ex;
    }
    double df = (double)(n - 1);
    warn_small_expected("chi2gof", least);
    drop_n(s, 2);
    push_real(s, chi2); push_real(s, df); push_real(s, gsl_cdf_chisq_Q(chi2, df));
  }
  free(o); free(e);
  return rc;
}

/* ---- one-way analysis of variance: y g ---- */

typedef struct { double label, sum, ss; size_t n; } Group;
typedef struct {
  Group *g; size_t k, n;
  double ssb, ssw, dfb, dfw, F, p;
} Anova;

static int cmp_double(const void *a, const void *b) {
  double x = *(const double *)a, y = *(const double *)b;
  return (x > y) - (x < y);
}

/* y: the observations; g: for each its group, a number (equal numbers, one
   group). The caller frees a->g. */
static int anova_core(Stack *s, const char *what, Anova *a) {
  double *y, *g; size_t n;
  if (two_vectors(s, what, &y, &g, &n) != 0) return -1;
  int rc = all_finite(what, y, n);
  if (rc == 0) rc = all_finite(what, g, n);
  double *labels = NULL;
  a->g = NULL;
  if (rc == 0) {
    labels = xmalloc(n * sizeof *labels);
    memcpy(labels, g, n * sizeof *labels);
    qsort(labels, n, sizeof *labels, cmp_double);
    size_t k = 0;
    for (size_t i = 0; i < n; i++) if (i == 0 || labels[i] != labels[i - 1]) labels[k++] = labels[i];
    if (k < 2) rc = mm_error("%s: needs at least 2 groups (the second vector says which group each value belongs to)", what);
    else if (n <= k) rc = mm_error("%s: %zu values in %zu groups leave nothing to estimate the variance within them", what, n, k);
    else {
      a->g = xcalloc(k, sizeof *a->g);
      a->k = k; a->n = n;
      for (size_t j = 0; j < k; j++) a->g[j].label = labels[j];
      double grand = 0.0;
      for (size_t i = 0; i < n; i++) {
        double *hit = bsearch(&g[i], labels, k, sizeof *labels, cmp_double);
        Group *gr = &a->g[hit - labels];
        gr->n++; gr->sum += y[i];
        grand += y[i];
      }
      grand /= (double)n;
      a->ssb = 0.0; a->ssw = 0.0;
      for (size_t j = 0; j < k; j++) {
        double m = a->g[j].sum / (double)a->g[j].n;
        a->ssb += (double)a->g[j].n * (m - grand) * (m - grand);
      }
      for (size_t i = 0; i < n; i++) {
        double *hit = bsearch(&g[i], labels, k, sizeof *labels, cmp_double);
        Group *gr = &a->g[hit - labels];
        double d = y[i] - gr->sum / (double)gr->n;
        gr->ss += d * d;
        a->ssw += d * d;
      }
      a->dfb = (double)(k - 1); a->dfw = (double)(n - k);
      if (!(a->ssw > 0)) {
        rc = mm_error("%s: the values do not vary within the groups, so there is nothing to test against", what);
        free(a->g); a->g = NULL;
      } else {
        a->F = (a->ssb / a->dfb) / (a->ssw / a->dfw);
        a->p = gsl_cdf_fdist_Q(a->F, a->dfb, a->dfw);
      }
    }
  }
  free(labels); free(y); free(g);
  return rc;
}

/* y g -- F df1 df2 p */
static int op_anova(Stack *s) {
  Anova a;
  if (anova_core(s, "anova", &a) != 0) return -1;
  free(a.g);
  drop_n(s, 2);
  push_real(s, a.F); push_real(s, a.dfb); push_real(s, a.dfw); push_real(s, a.p);
  return 0;
}

/* y g --, printed */
static int op_anovatab(Stack *s) {
  Anova a;
  if (anova_core(s, "anovatab", &a) != 0) return -1;
  printf("  %-10s %6s %14s %14s\n", "group", "n", "mean", "sd");
  for (size_t j = 0; j < a.k; j++) {
    const Group *g = &a.g[j];
    printf("  %-10.6g %6zu %14.6f ", g->label, g->n, g->sum / (double)g->n);
    if (g->n > 1) printf("%14.6f\n", sqrt(g->ss / (double)(g->n - 1)));
    else printf("%14s\n", "-");
  }
  printf("\n  %-10s %14s %6s %14s %12s %10s\n", "source", "sum of squares", "df", "mean square", "F", "p");
  printf("  %-10s %14.6f %6.0f %14.6f %12.6f %10.6f\n", "between", a.ssb, a.dfb, a.ssb / a.dfb, a.F, a.p);
  printf("  %-10s %14.6f %6.0f %14.6f\n", "within", a.ssw, a.dfw, a.ssw / a.dfw);
  printf("  %-10s %14.6f %6.0f\n", "total", a.ssb + a.ssw, a.dfb + a.dfw);
  free(a.g);
  drop_n(s, 2);
  return 0;
}

/* ---- ranks and rank correlation ---- */

typedef struct { double v; size_t i; } Ranked;
static int cmp_ranked(const void *a, const void *b) {
  double x = ((const Ranked *)a)->v, y = ((const Ranked *)b)->v;
  return (x > y) - (x < y);
}

/* The ranks of v, from 1; equal values share the mean of their ranks. */
static void ranks_of(const double *v, size_t n, double *r) {
  Ranked *o = xmalloc(n * sizeof *o);
  for (size_t i = 0; i < n; i++) { o[i].v = v[i]; o[i].i = i; }
  qsort(o, n, sizeof *o, cmp_ranked);
  for (size_t i = 0; i < n;) {
    size_t j = i;
    while (j + 1 < n && o[j + 1].v == o[i].v) j++;
    double mean_rank = 0.5 * (double)(i + j) + 1.0;
    for (size_t k = i; k <= j; k++) r[o[k].i] = mean_rank;
    i = j + 1;
  }
  free(o);
}

/* v -- r, the same shape */
static int op_rank(Stack *s) {
  double *v; size_t n;
  if (vector_at(s, 0, "rank", &v, &n) != 0) return -1;
  if (all_finite("rank", v, n) != 0) { free(v); return -1; }
  double *r = xmalloc(n * sizeof *r);
  ranks_of(v, n, r);
  gsl_matrix *m = s->items[s->top].matrix_real;
  for (size_t i = 0; i < n; i++) {
    if (m->size2 == 1) gsl_matrix_set(m, i, 0, r[i]);
    else gsl_matrix_set(m, 0, i, r[i]);
  }
  free(v); free(r);
  return 0;
}

/* x y -- rho */
static int op_spearman(Stack *s) {
  double *x, *y; size_t n;
  if (two_vectors(s, "spearman", &x, &y, &n) != 0) return -1;
  int rc = 0;
  if (n < 2) rc = mm_error("spearman: needs at least 2 pairs");
  if (rc == 0) rc = all_finite("spearman", x, n);
  if (rc == 0) rc = all_finite("spearman", y, n);
  if (rc == 0) {
    double *rx = xmalloc(n * sizeof *rx), *ry = xmalloc(n * sizeof *ry);
    ranks_of(x, n, rx); ranks_of(y, n, ry);
    if (!(gsl_stats_variance(rx, 1, n) > 0) || !(gsl_stats_variance(ry, 1, n) > 0))
      rc = mm_error("spearman: one of the vectors does not vary, so it has no ranking to correlate");
    else {
      double rho = gsl_stats_correlation(rx, 1, ry, 1, n);
      drop_n(s, 2);
      push_real(s, rho);
    }
    free(rx); free(ry);
  }
  free(x); free(y);
  return rc;
}

/* ---- polynomial regression: x y n -- coeffs ---- */

#define POLYFIT_MAX_DEGREE 20

/* Least squares in the variable u = (x - centre) / spread, where the powers
   stay of a size, then the polynomial in u written out in x. The
   coefficients come highest power first, as pval and roots take them. */
static int op_polyfit(Stack *s) {
  stack_coerce_real(s, 0);
  if (s->items[s->top].type != TYPE_REAL) return mm_error("polyfit: needs two vectors and the degree: x y n polyfit");
  double dreal = s->items[s->top].real;
  if (!whole_in(dreal, 0.0, POLYFIT_MAX_DEGREE))
    return mm_error("polyfit: the degree must be a whole number from 0 to %d", POLYFIT_MAX_DEGREE);
  size_t deg = (size_t)dreal, p = deg + 1;
  double *x, *y; size_t nx, n;
  if (vector_at(s, 2, "polyfit", &x, &nx) != 0) return -1;
  if (vector_at(s, 1, "polyfit", &y, &n) != 0) { free(x); return -1; }
  int rc = 0;
  if (nx != n) rc = mm_error("polyfit: the vectors have %zu and %zu elements", nx, n);
  else if (n < p) rc = mm_error("polyfit: a polynomial of degree %zu has %zu coefficients, more than the %zu points", deg, p, n);
  if (rc == 0) rc = all_finite("polyfit", x, n);
  if (rc == 0) rc = all_finite("polyfit", y, n);
  if (rc == 0) {
    double lo = gsl_stats_min(x, 1, n), hi = gsl_stats_max(x, 1, n);
    double centre = 0.5 * (lo + hi), spread = 0.5 * (hi - lo);
    if (!(spread > 0)) {
      if (deg > 0) rc = mm_error("polyfit: every x is the same, which fixes a constant and nothing more");
      spread = 1.0;
    }
    if (rc == 0) {
      gsl_matrix *V = gsl_matrix_alloc(n, p);
      for (size_t i = 0; i < n; i++) {
        double u = (x[i] - centre) / spread, pw = 1.0;
        for (size_t j = 0; j < p; j++) { gsl_matrix_set(V, i, j, pw); pw *= u; }
      }
      gsl_vector_view yv = gsl_vector_view_array(y, n);
      gsl_vector *c = gsl_vector_alloc(p);
      gsl_matrix *cov = gsl_matrix_alloc(p, p);
      gsl_multifit_linear_workspace *ws = gsl_multifit_linear_alloc(n, p);
      double chisq;
      size_t rank;
      int st = gsl_multifit_linear_tsvd(V, &yv.vector, 1e-12, c, cov, &chisq, &rank, ws);
      gsl_multifit_linear_free(ws);
      gsl_matrix_free(V); gsl_matrix_free(cov);
      if (st != 0 || rank < p)
        rc = mm_error("polyfit: the points do not determine a polynomial of degree %zu (too few different x)", deg);
      else {
        /* sum c_j u^j with u = (x - centre)/spread, written out in x by
           Horner's scheme: q <- q * (x - centre)/spread + c_j */
        double out[POLYFIT_MAX_DEGREE + 2] = { 0.0 };      /* out[k] is the coefficient of x^k */
        size_t len = 1;
        out[0] = gsl_vector_get(c, deg);
        for (size_t j = deg; j-- > 0;) {
          double next[POLYFIT_MAX_DEGREE + 2];
          for (size_t k = 0; k <= len; k++) {
            double below = k > 0 ? out[k - 1] : 0.0, here = k < len ? out[k] : 0.0;
            next[k] = (below - centre * here) / spread;
          }
          next[0] += gsl_vector_get(c, j);
          len++;
          memcpy(out, next, len * sizeof *out);
        }
        double rev[POLYFIT_MAX_DEGREE + 1];
        for (size_t j = 0; j < p; j++) rev[j] = out[deg - j];
        drop_n(s, 3);
        rc = push_row(s, rev, p);
      }
      gsl_vector_free(c);
    }
  }
  free(x); free(y);
  return rc;
}

static const Op table[] = {
  { "mean",     1, op_mean,     "Statistics", "v -- m", "mean of a vector (a real; cmean gives column means as a row)", "[1 5 $ 2 4 4 4 6] mean" },
  { "sd",       1, op_sd,       "Statistics", "v -- s", "sample standard deviation (n-1) of a vector", "[1 5 $ 2 4 4 4 6] sd" },
  { "sem",      1, op_sem,      "Statistics", "v -- se", "standard error of the mean, sd/sqrt(n)", "[1 5 $ 2 4 4 4 6] sem" },
  { "median",   1, op_median,   "Statistics", "v -- m", "median", "[1 5 $ 5 1 4 2 3] median" },
  { "quantile", 2, op_quantile, "Statistics", "v p -- q", "the p-quantile (linear interpolation between order statistics)", "[1 5 $ 5 1 4 2 3] 0.9 quantile" },
  { "skew",     1, op_skew,     "Statistics", "v -- g", "skewness", "[1 5 $ 1 2 3 4 10] skew" },
  { "kurt",     1, op_kurt,     "Statistics", "v -- k", "excess kurtosis", "[1 5 $ 1 2 3 4 10] kurt" },
  { "cov",      2, op_cov,      "Statistics", "x y -- c", "sample covariance of two vectors", "[1 4 $ 1 2 3 4] [1 4 $ 2 4 5 9] cov" },
  { "corr",     2, op_corr,     "Statistics", "x y -- r", "Pearson correlation of two vectors", "[1 4 $ 1 2 3 4] [1 4 $ 2 4 5 9] corr" },
  { "movavg",   2, op_movavg,   "Statistics", "v n -- v2", "trailing moving average over n values (partial means at the start)", "[1 6 $ 1 2 3 4 5 6] 3 movavg" },
  { "hist",     2, op_hist,     "Statistics", "v k -- M", "histogram with k equal bins between min and max: bin centre, count", "[1 8 $ 1 2 2 3 3 3 4 9] 4 hist" },
  { "linfit",   2, op_linfit,   "Curve fitting", "x y -- [a,b,r2]", "least-squares line y = a + b x and R²", "[1 4 $ 1 2 3 4] [1 4 $ 2 4 5 9] linfit" },
  { "expfit",   2, op_expfit,   "Curve fitting", "x y -- [a,b,r2]", "exponential fit y = a e^(b x) (least squares on ln y), y > 0", "[1 4 $ 1 2 3 4] [1 4 $ 2.7 7.4 20 55] expfit" },
  { "logfit",   2, op_logfit,   "Curve fitting", "x y -- [a,b,r2]", "logarithmic fit y = a + b ln x, x > 0", "[1 4 $ 1 2 3 4] [1 4 $ 1 1.7 2.1 2.4] logfit" },
  { "powfit",   2, op_powfit,   "Curve fitting", "x y -- [a,b,r2]", "power fit y = a x^b (least squares on logs), x, y > 0", "[1 4 $ 1 2 3 4] [1 4 $ 2 8 18 32] powfit" },
  { "ols",      2, op_ols,      "Curve fitting", "X y -- beta", "multiple regression of y on the columns of X with an intercept added: beta as a column (intercept first)", "[4 1 $ 1 2 3 4] [4 1 $ 2 4 5 9] ols" },
  { "olstab",   2, op_olstab,   "Curve fitting", "X y -- M r2", "the regression table: coefficient, standard error, t, two-sided p per row (intercept first), and R²", "[4 1 $ 1 2 3 4] [4 1 $ 2 4 5 9] olstab" },
  { "polyfit",  3, op_polyfit,  "Curve fitting", "x y n -- coeffs", "least-squares polynomial of degree n through the points; the coefficients feed pval and roots", "[0 1 2 3] [1 3 11 31] 2 polyfit" },
  { "ttest",    2, op_ttest,    "Tests", "v mu -- tstat df p", "one-sample t test: is the mean of v different from mu?", "[5.1 4.9 5.6 5.8 6.0] 5 ttest" },
  { "ttest2",   2, op_ttest2,   "Tests", "x y -- tstat df p", "two-sample t test of equal means, variances free to differ (Welch)", "[5.1 4.9 5.6 5.8] [6.0 6.3 5.9 6.8 7.1] ttest2" },
  { "ttest2eq", 2, op_ttest2eq, "Tests", "x y -- tstat df p", "two-sample t test of equal means with one pooled variance (the classical test)", "[5.1 4.9 5.6 5.8] [6.0 6.3 5.9 6.8 7.1] ttest2eq" },
  { "ttestpair", 2, op_ttestpair, "Tests", "x y -- tstat df p", "paired t test: is the mean difference between x and y zero?", "[10 12 9 11] [11 14 9 13] ttestpair" },
  { "chi2test", 1, op_chi2test, "Tests", "M -- chi2 df p", "chi-square test that the rows and columns of a table of counts are independent", "[12 8; 5 15] chi2test" },
  { "chi2gof",  2, op_chi2gof,  "Tests", "obs expect -- chi2 df p", "chi-square goodness of fit of observed counts to expected ones", "[18 22 20 25 15] [1 1 1 1 1] chi2gof" },
  { "anova",    2, op_anova,    "Tests", "y grp -- Fstat df1 df2 p", "one-way analysis of variance: do the groups of y share a mean?", "[5 6 7 8 9 10 14 15 16] [1 1 1 2 2 2 3 3 3] anova" },
  { "anovatab", 2, op_anovatab, "Tests", "y grp --", "print the analysis of variance table and the groups' sizes, means and standard deviations", "[5 6 7 8 9 10 14 15 16] [1 1 1 2 2 2 3 3 3] anovatab" },
  { "rank",     1, op_rank,     "Tests", "v -- v2", "ranks of the values, from 1; equal values share the mean of their ranks", "[30 10 20 10] rank" },
  { "spearman", 2, op_spearman, "Tests", "x y -- rho", "Spearman rank correlation of two vectors", "[1 2 3 4 5] [2 1 4 3 5] spearman" },
  { "tcdf",     2, op_tcdf,     "Distributions", "x df -- p", "Student t cumulative distribution", "2 10 tcdf" },
  { "tinv",     2, op_tinv,     "Distributions", "p df -- x", "Student t quantile", "0.975 10 tinv" },
  { "chi2cdf",  2, op_chi2cdf,  "Distributions", "x df -- p", "chi-square cumulative distribution", "3.84 1 chi2cdf" },
  { "chi2inv",  2, op_chi2inv,  "Distributions", "p df -- x", "chi-square quantile", "0.95 1 chi2inv" },
  { "fcdf",     3, op_fcdf,     "Distributions", "x df1 df2 -- p", "F cumulative distribution", "4 2 10 fcdf" },
  { "finv",     3, op_finv,     "Distributions", "p df1 df2 -- x", "F quantile", "0.95 2 10 finv" },
  { "binompdf", 3, op_binompdf, "Distributions", "k n p -- P", "binomial probability of k successes in n trials", "3 10 0.5 binompdf" },
  { "binomcdf", 3, op_binomcdf, "Distributions", "k n p -- P", "binomial probability of at most k successes", "3 10 0.5 binomcdf" },
  { "poispdf",  2, op_poispdf,  "Distributions", "k mu -- P", "Poisson probability of k events with mean mu", "2 3 poispdf" },
  { "poiscdf",  2, op_poiscdf,  "Distributions", "k mu -- P", "Poisson probability of at most k events", "2 3 poiscdf" },
};

const Module mm41_mod_stat = {
  "stat", "1.1", "descriptive statistics, curve fitting, regression, t/chi-square/ANOVA tests, rank correlation, t/chi-square/F/binomial/Poisson distributions",
  table, (int)(sizeof table / sizeof table[0]), NULL, NULL, 0
};
