/*
 * This file is part of MM-41
 *
 * MM-41 is free software: you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option) any later
 * version. See <https://www.gnu.org/licenses/>.
 */

/* Time arithmetic in the HP-41's H.MMSS form: the hours before the point,
   then two digits of minutes, two of seconds and any fraction of a second,
   so 1.3045 is 1 h 30 min 45 s. hms converts decimal hours to it, hr back;
   hms+ and hms- add and subtract in it; time is the clock in it. The same
   words serve angles in degrees, minutes and seconds (D.MMSS), as on the
   HP-41. The "HH:MM[:SS]" strings that now, sunrise and sunset give are
   accepted wherever an H.MMSS number is (hr, hms+, hms-); hms>str and
   str>hms convert between the two. A stopwatch (runsw stopsw rclsw clrsw)
   reads in the same form. */

#define _POSIX_C_SOURCE 200809L
#include "hms.h"
#include "errors.h"
#include "ops.h"
#include "stack.h"
#include <ctype.h>
#include <gsl/gsl_matrix.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---- the two conversions ----------------------------------------------- */

/* decimal hours -> H.MMSS */
static double to_hms(double x) {
  if (!isfinite(x)) return x;
  double sign = x < 0 ? -1 : 1, a = fabs(x);
  double secs = a * 3600 + 1e-9;                /* the epsilon keeps 59.999999999 from becoming a minute short */
  double h = floor(secs / 3600);
  double rem = secs - 3600 * h;
  double m = floor(rem / 60);
  double s = rem - 60 * m - 1e-9;
  if (s < 0) s = 0;
  s = round(s * 1e9) / 1e9;                     /* 44.999999999 -> 45 */
  if (s >= 60) { s = 0; m += 1; }
  if (m >= 60) { m = 0; h += 1; }
  return sign * (h + m / 100 + s / 10000);
}

/* H.MMSS -> decimal hours. Minutes or seconds past 59 carry over, as on the
   HP-41: 1.60 is 2 hours. (hms never produces such a number, but a value read
   off a display rounded to four places, 0.5960 for 0.59599999, may be one.) */
static double to_hr(double x) {
  if (!isfinite(x)) return x;
  double sign = x < 0 ? -1 : 1, a = fabs(x);
  double h = floor(a);
  double f = (a - h) * 100;
  double m = floor(f + 1e-9);
  double s = (f - m) * 100;
  s = round(s * 1e9) / 1e9;
  if (s < 0) s = 0;
  return sign * (h + m / 60 + s / 3600);
}

/* "HH:MM", "HH:MM:SS", "H:MM", with an optional sign -> H.MMSS; 0 when it is one */
static int parse_time(const char *t, double *hmmss) {
  const char *p = t;
  while (isspace((unsigned char)*p)) p++;
  double sign = 1;
  if (*p == '-') { sign = -1; p++; } else if (*p == '+') p++;
  long h = 0, m = 0; double sec = 0;
  int n = 0, got = sscanf(p, "%ld:%ld:%lf%n", &h, &m, &sec, &n);
  if (got != 3) { sec = 0; n = 0; got = sscanf(p, "%ld:%ld%n", &h, &m, &n); }
  const char *rest = p + n;
  while (isspace((unsigned char)*rest)) rest++;
  if (got < 2 || *rest || h < 0 || m < 0 || m > 59 || sec < 0 || sec >= 60) return -1;
  *hmmss = sign * ((double)h + (double)m / 100 + sec / 10000);
  return 0;
}

/* Wherever a time in H.MMSS is expected, a time string -- what now, sunrise,
   sunset, dawn and dusk give -- serves as well: the item `depth` below the top
   becomes its H.MMSS number. 0 if it is now a number or was not a string. */
static int accept_time_string(Stack *s, const char *what, int depth) {
  if (s->top < depth) return 0;
  stack_element *e = &s->items[s->top - depth];
  if (e->type != TYPE_STRING) return 0;
  double v;
  if (parse_time(e->string, &v) != 0)
    return mm_error("%s: \"%s\" is not a time (\"HH:MM\" or \"HH:MM:SS\")", what, e->string);
  stack_element_free(e);
  e->type = TYPE_REAL;
  e->real = v;
  return 0;
}

/* Apply f to the real on top, or to every element of a real matrix on top. */
static int map_top(Stack *s, const char *what, int to_hms_form) {
  if (s->top < 0) return mm_error("%s: stack is empty", what);
  if (s->items[s->top].type == TYPE_STRING) {
    if (to_hms_form) return mm_error("hms: takes decimal hours; a time string becomes decimal hours with hr, H.MMSS with str>hms");
    if (accept_time_string(s, what, 0) != 0) return -1;
  }
  stack_coerce_real(s, 0);
  stack_element *e = &s->items[s->top];
  if (e->type == TYPE_MATRIX_REAL) {
    const gsl_matrix *m = e->matrix_real;
    gsl_matrix *r = gsl_matrix_alloc(m->size1, m->size2);
    if (!r) return mm_error("%s: out of memory", what);
    for (size_t i = 0; i < m->size1; i++)
      for (size_t j = 0; j < m->size2; j++) {
        double v = gsl_matrix_get(m, i, j);
        gsl_matrix_set(r, i, j, to_hms_form ? to_hms(v) : to_hr(v));
      }
    stack_element old = pop(s); stack_element_free(&old);
    push_matrix_real(s, r);
    return 0;
  }
  if (e->type != TYPE_REAL) return mm_error("%s: needs a number or a real matrix", what);
  e->real = to_hms_form ? to_hms(e->real) : to_hr(e->real);
  return 0;
}

int op_hms(Stack *s) { return map_top(s, "hms", 1); }
int op_hr(Stack *s)  { return map_top(s, "hr", 0); }

static int hms_arith(Stack *s, const char *what, int sign) {
  double y, x;
  if (accept_time_string(s, what, 0) != 0 || accept_time_string(s, what, 1) != 0) return -1;
  if (pop_two_reals(s, what, &y, &x) != 0) return -1;
  push_real(s, to_hms(to_hr(y) + sign * to_hr(x)));
  return 0;
}
int op_hms_plus(Stack *s)  { return hms_arith(s, "hms+", 1); }
int op_hms_minus(Stack *s) { return hms_arith(s, "hms-", -1); }

/* ---- strings --------------------------------------------------------------- */

/* H.MMSS -> "HH:MM:SS" (seconds rounded to the nearest whole second) */
int op_hms_to_str(Stack *s) {
  double x;
  if (accept_time_string(s, "hms>str", 0) != 0) return -1;      /* "17:55" -> "17:55:00" */
  if (pop_real_arg(s, "hms>str", &x) != 0) return -1;
  if (!isfinite(x) || fabs(x) > 1e9) { push_real(s, x); return mm_error("hms>str: %g is not a time", x); }
  double hours = to_hr(x);
  double sign = hours < 0 ? -1 : 1;
  double secs = floor(fabs(hours) * 3600 + 0.5);      /* whole seconds; doubles, so no overflow at any size */
  double h = floor(secs / 3600), m = fmod(floor(secs / 60), 60), sec = fmod(secs, 60);
  char buf[64];
  snprintf(buf, sizeof buf, "%s%02.0f:%02.0f:%02.0f", sign < 0 ? "-" : "", h, m, sec);
  push_string(s, buf);
  return 0;
}

int op_str_to_hms(Stack *s) {
  char *t;
  if (pop_string_arg(s, "str>hms", &t) != 0) return -1;
  double v;
  if (parse_time(t, &v) != 0) {
    push_string(s, t); free(t);
    return mm_error("str>hms: expected a time \"HH:MM\" or \"HH:MM:SS\"");
  }
  free(t);
  push_real(s, v);
  return 0;
}

/* ---- the clock and the stopwatch ----------------------------------------------- */

int op_time(Stack *s) {
  time_t now = time(NULL);
  struct tm tm_now;
  if (now == (time_t)-1 || !localtime_r(&now, &tm_now)) return mm_error("time: cannot read the clock");
  push_real(s, tm_now.tm_hour + tm_now.tm_min / 100.0 + tm_now.tm_sec / 10000.0);
  return 0;
}

static double sw_accum;           /* seconds counted while stopped */
static double sw_started;         /* monotonic seconds at the last runsw */
static int sw_running;

static double mono_now(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec + ts.tv_nsec / 1e9;
}

static double sw_elapsed(void) {
  return sw_accum + (sw_running ? mono_now() - sw_started : 0);
}

int op_runsw(Stack *s) {
  (void)s;
  if (!sw_running) { sw_started = mono_now(); sw_running = 1; }
  return 0;
}
int op_stopsw(Stack *s) {
  (void)s;
  if (sw_running) { sw_accum += mono_now() - sw_started; sw_running = 0; }
  return 0;
}
int op_rclsw(Stack *s) {
  push_real(s, to_hms(sw_elapsed() / 3600));
  return 0;
}
int op_clrsw(Stack *s) {
  (void)s;
  sw_accum = 0; sw_running = 0;
  return 0;
}
