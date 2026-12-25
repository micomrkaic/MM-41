/*
 * This file is part of MM-41
 *
 * MM-41 is free software: you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option) any later
 * version. See <https://www.gnu.org/licenses/>.
 */

/* mathpac: what the HP-41C Math Pac had and MM-41 did not.
 *
 * The Math Pac (00041-15003) held ten programs. Matrices, the root finder,
 * polynomials, integration, differential equations, complex operations and
 * the hyperbolics have long been commands here; this module adds the other
 * three -- Fourier series, triangle solutions, coordinate transformations --
 * and, with them, the conversions that sat on the 41's keyboard (R-P, P-R,
 * D-R, R-D) and the number bases of the earlier HP-65 and HP-67 Math Pacs.
 *
 * The pac's programs prompted for their inputs and showed the results one
 * R/S at a time. Here each is a command with its arguments on the stack and
 * its result as one object:
 *
 *   a triangle     a 2x3 matrix, the sides a b c over the angles A B C that
 *                  lie opposite them (the pac numbered them round the
 *                  triangle, S1 A1 S2 A2 S3 A3, with A1 between S1 and S2);
 *   a frame        selected once with setframe or setframe3, after which
 *                  toframe and fromframe take only the points;
 *   a series       a matrix with a row a_k b_k for each frequency from 0.
 *
 * Angles are in radians, as everywhere in MM-41; d>r and r>d convert.
 * The pac's worked examples are in tests/golden/mathpac.rpn.
 */

#define _POSIX_C_SOURCE 200809L        /* fileno, in print_fun.h */

#include "module.h"
#include "errors.h"
#include "stack.h"
#include "xt.h"
#include "print_fun.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <gsl/gsl_matrix.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define TRY(e) do { if ((e) != 0) return -1; } while (0)

/* ---------------------------------------------------------------------- */
/* small helpers                                                           */
/* ---------------------------------------------------------------------- */

/* The n numbers of a row or column vector on top of the stack, popped. */
static int pop_vector(Stack *s, const char *what, const char *wanted, size_t n, double *v) {
  if (stack_top_type(s) != TYPE_MATRIX_REAL) return mm_error("%s: needs %s", what, wanted);
  const gsl_matrix *m = s->items[s->top].matrix_real;
  if (!((m->size1 == 1 && m->size2 == n) || (m->size2 == 1 && m->size1 == n)))
    return mm_error("%s: needs %s", what, wanted);
  for (size_t i = 0; i < n; i++) {
    v[i] = m->size1 == 1 ? gsl_matrix_get(m, 0, i) : gsl_matrix_get(m, i, 0);
    if (!isfinite(v[i])) return mm_error("%s: %s holds a value that is not a finite number", what, wanted);
  }
  stack_element e = pop(s);
  stack_element_free(&e);
  return 0;
}

/* A whole number from lo to hi on top of the stack, popped: 2.5 is not
   quietly taken for 2. */
static int pop_whole(Stack *s, const char *what, const char *name, long lo, long hi, long *out) {
  double x;
  TRY(pop_real_arg(s, what, &x));
  if (!whole_in(x, (double)lo, (double)hi))
    return mm_error("%s: %s must be a whole number from %ld to %ld", what, name, lo, hi);
  *out = (long)x;
  return 0;
}

static int finite_arg(const char *what, const char *name, double x) {
  if (!isfinite(x)) return mm_error("%s: %s is not a finite number", what, name);
  return 0;
}

/* ---------------------------------------------------------------------- */
/* degrees and radians, polar and rectangular                              */
/* ---------------------------------------------------------------------- */

static double to_rad(double d) { return d * (M_PI / 180.0); }
static double to_deg(double r) { return r * (180.0 / M_PI); }

static int angle_convert(Stack *s, const char *what, double (*f)(double)) {
  stack_coerce_real(s, 0);
  if (stack_top_type(s) == TYPE_REAL) { s->items[s->top].real = f(s->items[s->top].real); return 0; }
  if (stack_top_type(s) == TYPE_MATRIX_REAL) {
    gsl_matrix *m = s->items[s->top].matrix_real;
    for (size_t i = 0; i < m->size1; i++)
      for (size_t j = 0; j < m->size2; j++) gsl_matrix_set(m, i, j, f(gsl_matrix_get(m, i, j)));
    return 0;
  }
  return mm_error("%s: needs a real number or a real matrix", what);
}
static int op_d2r(Stack *s) { return angle_convert(s, "d>r", to_rad); }
static int op_r2d(Stack *s) { return angle_convert(s, "r>d", to_deg); }

/* x y -- r theta */
static int op_r2p(Stack *s) {
  double x, y;
  TRY(pop_two_reals(s, "r>p", &x, &y));
  push_real(s, hypot(x, y));
  push_real(s, atan2(y, x));
  return 0;
}

/* r theta -- x y */
static int op_p2r(Stack *s) {
  double r, th;
  TRY(pop_two_reals(s, "p>r", &r, &th));
  push_real(s, r * cos(th));
  push_real(s, r * sin(th));
  return 0;
}

/* ---------------------------------------------------------------------- */
/* triangles                                                               */
/* ---------------------------------------------------------------------- */

typedef struct { double a, b, c, A, B, C; } Triangle;

static int side_ok(const char *what, const char *name, double x) {
  if (!isfinite(x) || !(x > 0.0)) return mm_error("%s: side %s must be a positive number", what, name);
  return 0;
}
static int angle_ok(const char *what, const char *name, double x) {
  if (!isfinite(x) || !(x > 0.0 && x < M_PI))
    return mm_error("%s: angle %s must lie between 0 and pi (radians; 30 d>r for degrees)", what, name);
  return 0;
}

static void push_triangle(Stack *s, const Triangle *t) {
  gsl_matrix *m = gsl_matrix_alloc(2, 3);
  gsl_matrix_set(m, 0, 0, t->a); gsl_matrix_set(m, 0, 1, t->b); gsl_matrix_set(m, 0, 2, t->c);
  gsl_matrix_set(m, 1, 0, t->A); gsl_matrix_set(m, 1, 1, t->B); gsl_matrix_set(m, 1, 2, t->C);
  push_matrix_real(s, m);
}

/* The triangle on top of the stack, read but left there. */
static int top_triangle(Stack *s, const char *what, Triangle *t) {
  const char *wanted = "a triangle: the 2x3 matrix that sss, sas, asa, saa and ssa give";
  if (stack_top_type(s) != TYPE_MATRIX_REAL) return mm_error("%s: needs %s", what, wanted);
  const gsl_matrix *m = s->items[s->top].matrix_real;
  if (m->size1 != 2 || m->size2 != 3) return mm_error("%s: needs %s", what, wanted);
  t->a = gsl_matrix_get(m, 0, 0); t->b = gsl_matrix_get(m, 0, 1); t->c = gsl_matrix_get(m, 0, 2);
  t->A = gsl_matrix_get(m, 1, 0); t->B = gsl_matrix_get(m, 1, 1); t->C = gsl_matrix_get(m, 1, 2);
  return 0;
}

/* The angle opposite `a` in a triangle of sides a, b, c and half perimeter
   s, by the half-angle formula: it keeps its accuracy for needle-shaped
   triangles, where the law of cosines loses it. */
static double angle_from_sides(double a, double b, double c, double s) {
  return 2.0 * atan2(sqrt(fmax(0.0, (s - b) * (s - c))), sqrt(fmax(0.0, s * (s - a))));
}

/* a b c -- T */
static int op_sss(Stack *s) {
  Triangle t;
  TRY(pop_real_arg(s, "sss", &t.c)); TRY(pop_real_arg(s, "sss", &t.b)); TRY(pop_real_arg(s, "sss", &t.a));
  TRY(side_ok("sss", "a", t.a)); TRY(side_ok("sss", "b", t.b)); TRY(side_ok("sss", "c", t.c));
  if (!(t.a < t.b + t.c && t.b < t.a + t.c && t.c < t.a + t.b))
    return mm_error("sss: these sides close no triangle (each must be shorter than the other two together)");
  double h = 0.5 * (t.a + t.b + t.c);
  t.A = angle_from_sides(t.a, t.b, t.c, h);
  t.B = angle_from_sides(t.b, t.a, t.c, h);
  t.C = angle_from_sides(t.c, t.a, t.b, h);
  push_triangle(s, &t);
  return 0;
}

/* a C b -- T: two sides and the angle between them */
static int op_sas(Stack *s) {
  Triangle t;
  TRY(pop_real_arg(s, "sas", &t.b)); TRY(pop_real_arg(s, "sas", &t.C)); TRY(pop_real_arg(s, "sas", &t.a));
  TRY(side_ok("sas", "a", t.a)); TRY(angle_ok("sas", "C", t.C)); TRY(side_ok("sas", "b", t.b));
  double sh = sin(0.5 * t.C);
  t.c = sqrt((t.a - t.b) * (t.a - t.b) + 4.0 * t.a * t.b * sh * sh);   /* the law of cosines without its cancellation */
  t.A = atan2(t.a * sin(t.C), t.b - t.a * cos(t.C));
  t.B = M_PI - t.A - t.C;
  push_triangle(s, &t);
  return 0;
}

/* A c B -- T: two angles and the side between them */
static int op_asa(Stack *s) {
  Triangle t;
  TRY(pop_real_arg(s, "asa", &t.B)); TRY(pop_real_arg(s, "asa", &t.c)); TRY(pop_real_arg(s, "asa", &t.A));
  TRY(angle_ok("asa", "A", t.A)); TRY(side_ok("asa", "c", t.c)); TRY(angle_ok("asa", "B", t.B));
  t.C = M_PI - t.A - t.B;
  if (!(t.C > 0.0)) return mm_error("asa: the two angles leave nothing for the third (together they must stay below pi)");
  t.a = t.c * sin(t.A) / sin(t.C);
  t.b = t.c * sin(t.B) / sin(t.C);
  push_triangle(s, &t);
  return 0;
}

/* a B A -- T: a side, the angle at one end of it, and the angle opposite it */
static int op_saa(Stack *s) {
  Triangle t;
  TRY(pop_real_arg(s, "saa", &t.A)); TRY(pop_real_arg(s, "saa", &t.B)); TRY(pop_real_arg(s, "saa", &t.a));
  TRY(side_ok("saa", "a", t.a)); TRY(angle_ok("saa", "B", t.B)); TRY(angle_ok("saa", "A", t.A));
  t.C = M_PI - t.A - t.B;
  if (!(t.C > 0.0)) return mm_error("saa: the two angles leave nothing for the third (together they must stay below pi)");
  t.b = t.a * sin(t.B) / sin(t.A);
  t.c = t.a * sin(t.C) / sin(t.A);
  push_triangle(s, &t);
  return 0;
}

/* a b A -- T: two sides and the angle opposite the first. With A acute and
   b sin A < a < b two triangles have these parts: `second` picks the one
   whose angle B is obtuse. */
static int ssa(Stack *s, const char *what, int second) {
  Triangle t;
  TRY(pop_real_arg(s, what, &t.A)); TRY(pop_real_arg(s, what, &t.b)); TRY(pop_real_arg(s, what, &t.a));
  TRY(side_ok(what, "a", t.a)); TRY(side_ok(what, "b", t.b)); TRY(angle_ok(what, "A", t.A));
  double sinB = t.b * sin(t.A) / t.a;
  if (sinB > 1.0 + 1e-14)
    return mm_error("%s: no triangle has these parts (side a is too short to reach: it needs at least b sin A = %.10g)",
                    what, t.b * sin(t.A));
  if (sinB > 1.0) sinB = 1.0;
  int two = t.A < M_PI / 2 && t.a < t.b && sinB < 1.0;
  if (!two && t.a <= t.b && t.A >= M_PI / 2)
    return mm_error("%s: no triangle has these parts (opposite an angle of a quarter turn or more lies the longest side)", what);
  if (second && !two)
    return mm_error("%s: only one triangle has these parts (there are two when b sin A < a < b)", what);
  t.B = asin(sinB);
  if (second) t.B = M_PI - t.B;
  t.C = M_PI - t.A - t.B;
  if (!(t.C > 0.0)) return mm_error("%s: no triangle has these parts", what);
  t.c = t.a * sin(t.C) / sin(t.A);
  push_triangle(s, &t);
  return 0;
}
static int op_ssa(Stack *s)  { return ssa(s, "ssa", 0); }
static int op_ssa2(Stack *s) { return ssa(s, "ssa2", 1); }

/* T -- area */
static int op_triarea(Stack *s) {
  Triangle t;
  TRY(top_triangle(s, "triarea", &t));
  stack_element e = pop(s);
  stack_element_free(&e);
  push_real(s, 0.5 * t.a * t.b * sin(t.C));
  return 0;
}

/* T -- T, printed */
static int op_trishow(Stack *s) {
  Triangle t;
  TRY(top_triangle(s, "trishow", &t));
  const double side[3] = { t.a, t.b, t.c }, angle[3] = { t.A, t.B, t.C };
  char b1[64], b2[64], b3[64];
  printf("  %-6s %16s   %-8s %14s %14s\n", "side", "length", "opposite", "radians", "degrees");
  for (int i = 0; i < 3; i++)
    printf("  %-6c %16s   %-8c %14s %14s\n", "abc"[i], format_real_display(side[i], b1, sizeof b1),
           "ABC"[i], format_real_display(angle[i], b2, sizeof b2), format_real_display(to_deg(angle[i]), b3, sizeof b3));
  printf("  area %s   perimeter %s\n", format_real_display(0.5 * t.a * t.b * sin(t.C), b1, sizeof b1),
         format_real_display(t.a + t.b + t.c, b2, sizeof b2));
  return 0;
}

/* ---------------------------------------------------------------------- */
/* coordinate transformations                                              */
/* ---------------------------------------------------------------------- */

/* The frame in use: a second set of axes with its origin at `origin` of the
   first and turned by `theta` about `axis` (right-hand rule). A point p of
   the original system has the coordinates R^T (p - origin) in the frame,
   and a point q of the frame is R q + origin in the original system, where
   R is the rotation by theta about the axis. In two dimensions the axis is
   z and only the upper left 2x2 of R is used. */
static struct {
  int dim;                 /* 0: none set */
  double origin[3], axis[3], theta, R[3][3];
} frame;

static void frame_rotation(const double n[3], double theta) {
  double c = cos(theta), sn = sin(theta), v = 1.0 - c;
  double x = n[0], y = n[1], z = n[2];
  frame.R[0][0] = c + x * x * v;      frame.R[0][1] = x * y * v - z * sn; frame.R[0][2] = x * z * v + y * sn;
  frame.R[1][0] = y * x * v + z * sn; frame.R[1][1] = c + y * y * v;      frame.R[1][2] = y * z * v - x * sn;
  frame.R[2][0] = z * x * v - y * sn; frame.R[2][1] = z * y * v + x * sn; frame.R[2][2] = c + z * z * v;
}

/* origin theta -- */
static int op_setframe(Stack *s) {
  double theta, o[2];
  TRY(pop_real_arg(s, "setframe", &theta));
  TRY(finite_arg("setframe", "the angle", theta));
  TRY(pop_vector(s, "setframe", "the origin as a vector of two numbers: [x0 y0] theta setframe", 2, o));
  frame.dim = 2;
  frame.origin[0] = o[0]; frame.origin[1] = o[1]; frame.origin[2] = 0.0;
  frame.axis[0] = 0.0; frame.axis[1] = 0.0; frame.axis[2] = 1.0;
  frame.theta = theta;
  frame_rotation(frame.axis, theta);
  return 0;
}

/* origin axis theta -- */
static int op_setframe3(Stack *s) {
  double theta, o[3], n[3];
  TRY(pop_real_arg(s, "setframe3", &theta));
  TRY(finite_arg("setframe3", "the angle", theta));
  TRY(pop_vector(s, "setframe3", "the axis of rotation as a vector of three numbers: [x0 y0 z0] [a b c] theta setframe3", 3, n));
  TRY(pop_vector(s, "setframe3", "the origin as a vector of three numbers: [x0 y0 z0] [a b c] theta setframe3", 3, o));
  double len = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
  if (!(len > 0.0) || !isfinite(len)) {
    if (theta != 0.0) return mm_error("setframe3: the axis [0 0 0] points nowhere (for a shift alone give any axis and the angle 0)");
    n[0] = 0.0; n[1] = 0.0; n[2] = 1.0; len = 1.0;
  }
  frame.dim = 3;
  for (int i = 0; i < 3; i++) { frame.origin[i] = o[i]; frame.axis[i] = n[i] / len; }
  frame.theta = theta;
  frame_rotation(frame.axis, theta);
  return 0;
}

/* P -- P': a point (a vector of dim numbers, row or column) or a matrix
   with dim columns and a point in each row; the result has the same shape. */
static int transform(Stack *s, const char *what, int back) {
  if (frame.dim == 0)
    return mm_error("%s: no frame is set ([x0 y0] theta setframe, or [x0 y0 z0] [a b c] theta setframe3)", what);
  size_t d = (size_t)frame.dim;
  if (stack_top_type(s) != TYPE_MATRIX_REAL)
    return mm_error("%s: needs a point of the frame's %d coordinates as a vector, or a matrix with a point in each row", what, frame.dim);
  gsl_matrix *m = s->items[s->top].matrix_real;
  int column_point = m->size2 == 1 && m->size1 == d && d != 1;
  if (!column_point && m->size2 != d)
    return mm_error("%s: the frame has %d dimensions: a point is a vector of %d numbers, a set of points a matrix of %d columns (this one is %zu by %zu)",
                    what, frame.dim, frame.dim, frame.dim, m->size1, m->size2);
  size_t npoints = column_point ? 1 : m->size1;
  for (size_t r = 0; r < npoints; r++) {
    double p[3] = { 0.0, 0.0, 0.0 }, q[3] = { 0.0, 0.0, 0.0 };
    for (size_t k = 0; k < d; k++) p[k] = column_point ? gsl_matrix_get(m, k, 0) : gsl_matrix_get(m, r, k);
    if (back) {
      for (size_t i = 0; i < d; i++) {
        for (size_t k = 0; k < d; k++) q[i] += frame.R[i][k] * p[k];
        q[i] += frame.origin[i];
      }
    } else {
      for (size_t k = 0; k < d; k++) p[k] -= frame.origin[k];
      for (size_t i = 0; i < d; i++)
        for (size_t k = 0; k < d; k++) q[i] += frame.R[k][i] * p[k];
    }
    for (size_t k = 0; k < d; k++) {
      if (column_point) gsl_matrix_set(m, k, 0, q[k]);
      else gsl_matrix_set(m, r, k, q[k]);
    }
  }
  return 0;
}
static int op_toframe(Stack *s)   { return transform(s, "toframe", 0); }
static int op_fromframe(Stack *s) { return transform(s, "fromframe", 1); }

/* -- */
static int op_frame(Stack *s) {
  (void)s;
  if (frame.dim == 0) {
    printf("  no frame is set; [x0 y0] theta setframe, or [x0 y0 z0] [a b c] theta setframe3\n");
    return 0;
  }
  printf("  frame of %d dimensions\n  origin    ", frame.dim);
  for (int i = 0; i < frame.dim; i++) printf(" %.10g", frame.origin[i]);
  printf("\n  turned by  %.10g rad (%.10g degrees)", frame.theta, to_deg(frame.theta));
  if (frame.dim == 3) printf(" about the axis %.10g %.10g %.10g", frame.axis[0], frame.axis[1], frame.axis[2]);
  printf("\n");
  return 0;
}

/* ---------------------------------------------------------------------- */
/* Fourier series                                                          */
/* ---------------------------------------------------------------------- */

#define FOURIER_MAX_WORK 50000000.0     /* samples times frequencies */

/* y K -- C. The N samples y_j are f at t = j/N of the period, j from 0, and
   the series is a_0/2 + sum over k of a_k cos(2 pi k t) + b_k sin(2 pi k t):
   a_k = (2/N) sum y_j cos(2 pi k j / N), b_k with the sine. At k = N/2 the
   sine vanishes at every sample and the cosine is +-1, so that term is
   halved: the series then passes through the samples. */
static int op_fourier(Stack *s) {
  double kreal;
  TRY(pop_real_arg(s, "fourier", &kreal));
  const char *wanted = "the samples of one period as a vector, and the highest frequency wanted: y K fourier";
  if (stack_top_type(s) != TYPE_MATRIX_REAL) return mm_error("fourier: needs %s", wanted);
  const gsl_matrix *y = s->items[s->top].matrix_real;
  if (y->size1 != 1 && y->size2 != 1) return mm_error("fourier: needs %s", wanted);
  size_t n = y->size1 * y->size2;
  if (n < 2) return mm_error("fourier: a period needs at least two samples");
  if (!whole_in(kreal, 0.0, (double)(n / 2)))
    return mm_error("fourier: the highest frequency must be a whole number from 0 to %zu, half the %zu samples (above that the samples cannot tell frequencies apart)",
                    n / 2, n);
  size_t K = (size_t)kreal;
  if ((double)n * (double)(K + 1) > FOURIER_MAX_WORK)
    return mm_error("fourier: %zu samples times %zu frequencies is more work than a calculator should take on (the limit is %.0f)",
                    n, K + 1, FOURIER_MAX_WORK);
  for (size_t j = 0; j < n; j++)
    if (!isfinite(y->size2 == 1 ? gsl_matrix_get(y, j, 0) : gsl_matrix_get(y, 0, j)))
      return mm_error("fourier: sample %zu is not a finite number", j);
  gsl_matrix *c = gsl_matrix_alloc(K + 1, 2);
  for (size_t k = 0; k <= K; k++) {
    double a = 0.0, b = 0.0, ca = 0.0, cb = 0.0;          /* compensated sums */
    for (size_t j = 0; j < n; j++) {
      double yj = y->size2 == 1 ? gsl_matrix_get(y, j, 0) : gsl_matrix_get(y, 0, j);
      double ang = 2.0 * M_PI * (double)((k * j) % n) / (double)n;
      double ta = yj * cos(ang) - ca, sa = a + ta; ca = (sa - a) - ta; a = sa;
      double tb = yj * sin(ang) - cb, sb = b + tb; cb = (sb - b) - tb; b = sb;
    }
    double scale = 2.0 / (double)n;
    if (2 * k == n) { scale = 1.0 / (double)n; b = 0.0; }
    if (k == 0) b = 0.0;
    gsl_matrix_set(c, k, 0, a * scale);
    gsl_matrix_set(c, k, 1, b * scale);
  }
  stack_element e = pop(s);
  stack_element_free(&e);
  push_matrix_real(s, c);
  return 0;
}

static int top_series(Stack *s, const char *what, const gsl_matrix **c) {
  if (stack_top_type(s) != TYPE_MATRIX_REAL || s->items[s->top].matrix_real->size2 != 2)
    return mm_error("%s: needs a series: the matrix of two columns, a_k and b_k, that fourier gives", what);
  *c = s->items[s->top].matrix_real;
  return 0;
}

/* C -- P: a_k cos + b_k sin as c_k cos(2 pi k t - phi_k) */
static int op_fourpolar(Stack *s) {
  const gsl_matrix *c;
  TRY(top_series(s, "fourpolar", &c));
  gsl_matrix *m = s->items[s->top].matrix_real;
  for (size_t k = 0; k < m->size1; k++) {
    double a = gsl_matrix_get(m, k, 0), b = gsl_matrix_get(m, k, 1);
    gsl_matrix_set(m, k, 0, hypot(a, b));
    gsl_matrix_set(m, k, 1, atan2(b, a));
  }
  return 0;
}

static double series_at(const gsl_matrix *c, double t) {
  double u = t - floor(t);                       /* one period is as good as another */
  double sum = 0.5 * gsl_matrix_get(c, 0, 0);
  for (size_t k = 1; k < c->size1; k++) {
    double ang = 2.0 * M_PI * fmod((double)k * u, 1.0);
    sum += gsl_matrix_get(c, k, 0) * cos(ang) + gsl_matrix_get(c, k, 1) * sin(ang);
  }
  return sum;
}

/* C t -- y: the series at t, in periods; t a number or a matrix */
static int op_fourval(Stack *s) {
  stack_coerce_real(s, 0);
  value_type tt = stack_top_type(s);
  if (tt != TYPE_REAL && tt != TYPE_MATRIX_REAL)
    return mm_error("fourval: needs a series and where to evaluate it, a number or a real matrix, in periods: C t fourval");
  stack_element t = pop(s);
  const gsl_matrix *c;
  if (top_series(s, "fourval", &c) != 0) { stack_element_free(&t); return -1; }
  if (tt == TYPE_REAL) {
    if (!isfinite(t.real)) return mm_error("fourval: t is not a finite number");
    double v = series_at(c, t.real);
    stack_element e = pop(s);
    stack_element_free(&e);
    push_real(s, v);
    return 0;
  }
  gsl_matrix *m = t.matrix_real;
  for (size_t i = 0; i < m->size1; i++)
    for (size_t j = 0; j < m->size2; j++) {
      double x = gsl_matrix_get(m, i, j);
      if (!isfinite(x)) { stack_element_free(&t); return mm_error("fourval: t holds a value that is not a finite number"); }
      gsl_matrix_set(m, i, j, series_at(c, x));
    }
  stack_element e = pop(s);
  stack_element_free(&e);
  push_matrix_real(s, m);
  return 0;
}

/* xt n -- y: f at n equally spaced points of one period, y_j = f(j/n) */
static int op_fsample(Stack *s) {
  long n;
  double xt;
  TRY(pop_whole(s, "fsample", "the number of samples", 2, 1000000, &n));
  TRY(pop_real_arg(s, "fsample", &xt));
  TRY(xt_check(xt));
  gsl_matrix *y = gsl_matrix_alloc((size_t)n, 1);
  for (long j = 0; j < n; j++) {
    double t = (double)j / (double)n;
    int depth0 = s->top + 1;
    long errors_before = error_count;
    push_real(s, t);
    xt_exec(s, xt);
    if (error_count != errors_before) {
      gsl_matrix_free(y);
      return mm_error("  while evaluating %s at t = %.17g", xt_name(xt), t);
    }
    stack_coerce_real(s, 0);
    int left = s->top + 1 - depth0;
    if (left != 1 || stack_top_type(s) != TYPE_REAL) {
      gsl_matrix_free(y);
      return mm_error("fsample: %s must leave exactly one real result (t -- f(t)); it left %d item%s",
                      xt_name(xt), left, left == 1 ? "" : "s");
    }
    gsl_matrix_set(y, (size_t)j, 0, pop(s).real);
  }
  push_matrix_real(s, y);
  return 0;
}

/* ---------------------------------------------------------------------- */
/* number bases                                                            */
/* ---------------------------------------------------------------------- */

#define EXACT_LIMIT 9007199254740992.0          /* 2^53: whole numbers above it are not all there */

static const char digits36[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";

static int to_base(Stack *s, const char *what, double x, long base) {
  if (!isfinite(x)) return mm_error("%s: needs a finite number", what);
  double whole = floor(fabs(x)), frac = fabs(x) - whole;
  if (whole >= EXACT_LIMIT)
    return mm_error("%s: %.17g is beyond 2^53, where a real no longer holds every whole number", what, x);
  char buf[200];
  int pos = sizeof buf / 2, start = pos;            /* the whole part grows to the left, the fraction to the right */
  if (whole == 0.0) buf[--start] = '0';
  while (whole > 0.0) {
    double q = floor(whole / (double)base);
    buf[--start] = digits36[(int)(whole - q * (double)base)];
    whole = q;
  }
  if (x < 0.0) buf[--start] = '-';
  if (frac > 0.0) {
    /* the digits a double can vouch for: 53 bits' worth, less those the whole part took */
    int max_digits = (int)ceil(53.0 / log2((double)base));
    buf[pos++] = '.';
    for (int i = 0; i < max_digits && frac > 0.0; i++) {
      frac *= (double)base;
      double d = floor(frac);
      buf[pos++] = digits36[(int)d];
      frac -= d;
    }
  }
  buf[pos] = '\0';
  push_string(s, buf + start);
  return 0;
}

static int from_base(Stack *s, const char *what, const char *text, long base) {
  const char *p = text;
  while (isspace((unsigned char)*p)) p++;
  int negative = 0;
  if (*p == '+' || *p == '-') negative = *p++ == '-';
  /* the prefix C programmers write, where it cannot be mistaken for digits */
  if (p[0] == '0' && p[1] != '\0' &&
      ((base == 16 && (p[1] == 'x' || p[1] == 'X')) || (base == 8 && (p[1] == 'o' || p[1] == 'O')) ||
       (base == 2 && (p[1] == 'b' || p[1] == 'B')))) p += 2;
  double value = 0.0, place = 1.0;
  int seen = 0, point = 0;
  for (; *p; p++) {
    unsigned char ch = (unsigned char)*p;
    if (isspace(ch)) {
      const char *q = p;
      while (isspace((unsigned char)*q)) q++;
      if (*q == '\0') break;
      return mm_error("%s: a blank in the middle of \"%s\"", what, text);
    }
    if (ch == '.' && !point) { point = 1; continue; }
    int d = isdigit(ch) ? ch - '0' : isalpha(ch) ? toupper(ch) - 'A' + 10 : 99;
    if (!isalnum(ch) || d >= base)
      return mm_error("%s: '%c' is not a digit in base %ld", what, ch, base);
    seen = 1;
    if (point) { place /= (double)base; value += d * place; }
    else {
      value = value * (double)base + d;
      if (value >= EXACT_LIMIT)
        return mm_error("%s: \"%s\" is beyond 2^53, where a real no longer holds every whole number", what, text);
    }
  }
  if (!seen) return mm_error("%s: \"%s\" has no digits", what, text);
  push_real(s, negative ? -value : value);
  return 0;
}

/* x b -- "digits" */
static int op_tobase(Stack *s) {
  long base; double x;
  TRY(pop_whole(s, ">base", "the base", 2, 36, &base));
  TRY(pop_real_arg(s, ">base", &x));
  return to_base(s, ">base", x, base);
}

/* "digits" b -- x */
static int op_frombase(Stack *s) {
  long base; char *text;
  TRY(pop_whole(s, "base>", "the base", 2, 36, &base));
  TRY(pop_string_arg(s, "base>", &text));
  int rc = from_base(s, "base>", text, base);
  free(text);
  return rc;
}

static int op_tohex(Stack *s) {
  double x;
  TRY(pop_real_arg(s, ">hex", &x));
  return to_base(s, ">hex", x, 16);
}

static int op_fromhex(Stack *s) {
  char *text;
  TRY(pop_string_arg(s, "hex>", &text));
  int rc = from_base(s, "hex>", text, 16);
  free(text);
  return rc;
}

/* ---------------------------------------------------------------------- */

static const Op table[] = {
  { "sss", 3, op_sss, "Triangles", "a b c -- tri", "triangle from its three sides; tri holds the sides a b c over the angles opposite them, in radians", "3 4 5 sss" },
  { "sas", 3, op_sas, "Triangles", "a angC b -- tri", "triangle from two sides and the angle between them", "3 pi 2 / 4 sas" },
  { "asa", 3, op_asa, "Triangles", "angA c angB -- tri", "triangle from two angles and the side between them", "pi 4 / 10 pi 4 / asa" },
  { "saa", 3, op_saa, "Triangles", "a angB angA -- tri", "triangle from a side, the angle at one end of it and the angle opposite it", "5 pi 3 / pi 2 / saa" },
  { "ssa", 3, op_ssa, "Triangles", "a b angA -- tri", "triangle from two sides and the angle opposite the first; where two triangles fit, the one in which the angle opposite b is acute", "140 25 103 d>r ssa" },
  { "ssa2", 3, op_ssa2, "Triangles", "a b angA -- tri", "the second triangle of the ambiguous case, the angle opposite b obtuse (it exists when b sin A < a < b)", "7 10 30 d>r ssa2" },
  { "triarea", 1, op_triarea, "Triangles", "tri -- area", "area of a triangle", "3 4 5 sss triarea" },
  { "trishow", 1, op_trishow, "Triangles", "tri -- tri", "print a triangle: each side with the angle opposite it in radians and degrees, the area and the perimeter", "3 4 5 sss trishow" },
  { "d>r", 1, op_d2r, "Triangles", "deg -- rad", "degrees to radians", "180 d>r" },
  { "r>d", 1, op_r2d, "Triangles", "rad -- deg", "radians to degrees", "pi r>d" },
  { "setframe", 2, op_setframe, "Coordinates", "origin theta --", "select a second set of axes in the plane: its origin [x0 y0] and the angle it is turned by, counterclockwise", "[1 2] pi 6 / setframe" },
  { "setframe3", 3, op_setframe3, "Coordinates", "origin axis theta --", "select a second set of axes in space: its origin [x0 y0 z0] and the turn by theta about the axis [a b c] (right-hand rule)", "[0 0 0] [0 0 1] pi 2 / setframe3" },
  { "toframe", 1, op_toframe, "Coordinates", "pt -- pt'", "coordinates of a point in the selected frame", "[1 2] pi 6 / setframe [3 4] toframe" },
  { "fromframe", 1, op_fromframe, "Coordinates", "pt' -- pt", "back from the selected frame to the original coordinates", "[1 2] pi 6 / setframe [1 0] fromframe" },
  { "frame", 0, op_frame, "Coordinates", "--", "print the frame in use", "[1 2] pi 6 / setframe frame" },
  { "r>p", 2, op_r2p, "Coordinates", "x y -- radius theta", "rectangular to polar: the distance from the origin and the angle in (-pi, pi]", "3 4 r>p" },
  { "p>r", 2, op_p2r, "Coordinates", "radius theta -- x y", "polar to rectangular", "2 pi 6 / p>r" },
  { "fourier", 2, op_fourier, "Fourier series", "v k -- ser", "Fourier coefficients up to frequency k from the samples of one period (sample j at t = j/N): the series is a_0/2 + sum of a_k cos(2 pi k t) + b_k sin(2 pi k t)", "[1 2 3 2] 2 fourier" },
  { "fourpolar", 1, op_fourpolar, "Fourier series", "ser -- pol", "a series in polar form, each term c_k cos(2 pi k t - phi_k)", "[1 2 3 2] 2 fourier fourpolar" },
  { "fourval", 2, op_fourval, "Fourier series", "ser at -- y", "value of a series at a time counted in periods", "[1 2 3 2] 2 fourier 0.25 fourval" },
  { "fsample", 2, op_fsample, "Fourier series", "xt n -- v", "sample a word at n equally spaced points of one period: f(j/n) for j from 0, as a column", "@sin 4 fsample" },
  { ">base", 2, op_tobase, "Number bases", "x base -- s", "a number written in another base; a fraction is carried as far as a real holds it", "255 2 >base" },
  { "base>", 2, op_frombase, "Number bases", "s base -- x", "the number that digits spell in a base; letters in either case, a point allowed", "\"11111111\" 2 base>" },
  { ">hex", 1, op_tohex, "Number bases", "x -- s", "a number in hexadecimal (16 >base)", "255 >hex" },
  { "hex>", 1, op_fromhex, "Number bases", "s -- x", "the number a hexadecimal string spells (16 base>); 0x in front is allowed", "\"ff\" hex>" },
};

const Module mm41_mod_mathpac = {
  "mathpac", "1.0", "the rest of the HP-41 Math Pac: triangle solutions, coordinate transformations, Fourier series; polar and degree conversions, number bases",
  table, (int)(sizeof table / sizeof table[0]), NULL, NULL, 0
};
