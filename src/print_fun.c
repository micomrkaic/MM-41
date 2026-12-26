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

// An implementation of a heterogenous stack and some operations for an RPN calculator
// Mico Mrkaic, mrkaic.mico@gmail.com

#define _POSIX_C_SOURCE 200809L
#include "errors.h"
#include <gsl/gsl_complex.h>                // for GSL_IMAG, GSL_REAL, gsl_c...
#include <gsl/gsl_matrix_complex_double.h>  // for gsl_matrix_complex_get
#include <gsl/gsl_matrix_double.h>          // for gsl_matrix_get, gsl_matrix
#include <math.h>
#include <stdbool.h>                           // for fabs
#include <stdio.h>                          // for printf, size_t, snprintf
#include "stack.h"
#include "globals.h"
#include "print_fun.h"
#include "skins.h"
#include "labels.h"

/* print -0 as 0 */
static inline double nz(double x) { return x == 0.0 ? 0.0 : x; }

/* a decimal: rounded to the print precision in fixed mode, as stored otherwise */
static void print_decimal(int i, const mm_dec *d) {
  char buf[DECNUMDIGITS + 48];
  if (fixed_point) dec_to_fixed(d, print_precision, buf, sizeof buf);
  else dec_to_string(d, buf, sizeof buf);
  printf("[%d] 𝔻 : %s\n", i, buf);
}
#include <stdlib.h>                         // for calloc, free
#include <string.h>                         // for strlen
#include "globals.h"                        // for print_precision, fixed_point
#include "print_fun.h"                      // for print_complex_matrix, pri...
#include "stack.h"                          // for (anonymous struct)::(anon...

static const char *fmt_real(double x, char *buf, size_t n);
const char *format_real_display(double x, char *buf, size_t n) { return fmt_real(x, buf, n); }

/* A real in the current display mode. Fixed point falls back to scientific
   notation for a number it could only show as 0.000000 or as a 20-digit
   integer (|x| below 10^-precision or 1e15 and above), as a calculator does. */
static const char *fmt_real(double x, char *buf, size_t n) {
  double a = fabs(x);
  if (fixed_point && !(a != 0 && (a < pow(10.0, -print_precision) || a >= 1e15)))
    snprintf(buf, n, "%.*f", print_precision, nz(x));
  else if (fixed_point)
    snprintf(buf, n, "%.*e", print_precision, nz(x));
  else
    snprintf(buf, n, "%.*g", print_precision, nz(x));
  return buf;
}

/* The top of the stack with nothing around it: a real as a number, a
   decimal as stored, a string without quotes, a complex as (re,im), a
   matrix as rows of numbers separated by spaces. What a script pipes on. */
void print_top_plain(const Stack* stack) {
  if (stack->top == -1) return;
  const stack_element *e = &stack->items[stack->top];
  char b[64];
  switch (e->type) {
  case TYPE_REAL: printf("%s\n", fmt_real(e->real, b, sizeof b)); break;
  case TYPE_DECIMAL: { char d[DECNUMDIGITS + 48]; if (fixed_point) dec_to_fixed(&e->dec, print_precision, d, sizeof d); else dec_to_string(&e->dec, d, sizeof d); printf("%s\n", d); break; }
  case TYPE_STRING: printf("%s\n", e->string); break;
  case TYPE_COMPLEX: printf("(%s,", fmt_real(GSL_REAL(e->complex_val), b, sizeof b)); printf("%s)\n", fmt_real(GSL_IMAG(e->complex_val), b, sizeof b)); break;
  case TYPE_MATRIX_REAL:
    for (size_t i = 0; i < e->matrix_real->size1; i++) {
      for (size_t j = 0; j < e->matrix_real->size2; j++) printf("%s%s", j ? " " : "", fmt_real(gsl_matrix_get(e->matrix_real, i, j), b, sizeof b));
      printf("\n");
    }
    break;
  case TYPE_MATRIX_COMPLEX:
    for (size_t i = 0; i < e->matrix_complex->size1; i++) {
      for (size_t j = 0; j < e->matrix_complex->size2; j++) {
        gsl_complex z = gsl_matrix_complex_get(e->matrix_complex, i, j);
        printf("%s(%s,", j ? " " : "", fmt_real(GSL_REAL(z), b, sizeof b)); printf("%s)", fmt_real(GSL_IMAG(z), b, sizeof b));
      }
      printf("\n");
    }
    break;
  default: break;
  }
}

void print_top_scalar(const Stack* stack) {
  if (stack->top == -1) {
    printf("{}\n");
    return;
  }
  int i = stack->top;
  switch (stack->items[i].type) {
  case TYPE_REAL: {
    char b[64];
    printf("[%d] ℝ : %s\n", i, fmt_real(stack->items[i].real, b, sizeof b));
    break;
  }
  case TYPE_COMPLEX:
    if (fixed_point)
      printf("[%d] ℂ : (%.*f, %.*fi)\n", i,
	     print_precision, nz(GSL_REAL(stack->items[i].complex_val)),
	     print_precision, nz(GSL_IMAG(stack->items[i].complex_val)));
    else
      printf("[%d] ℂ : (%.*g, %.*gi)\n", i,
	     print_precision, nz(GSL_REAL(stack->items[i].complex_val)),
	     print_precision, nz(GSL_IMAG(stack->items[i].complex_val)));
    break;
  case TYPE_DECIMAL:
    print_decimal(i, &stack->items[i].dec);
    break;
  case TYPE_STRING:
    printf("[%d] 𝒮 : \"%s\"\n", i, stack->items[i].string);
    break;
  case TYPE_MATRIX_REAL:
    printf("[%d] Mℝ: %zu x %zu matrix\n", i, stack->items[i].matrix_real->size1,
           stack->items[i].matrix_real->size2);
    print_real_matrix(stack->items[i].matrix_real);
    break;
  case TYPE_MATRIX_COMPLEX:
    printf("[%d] Mℂ: %zu x %zu matrix\n", i, stack->items[i].matrix_complex->size1,
           stack->items[i].matrix_complex->size2);
    print_complex_matrix(stack->items[i].matrix_complex);
    break;
  default:
    break;
  }
}

/* the listing after each line: the plain one, or the current skin's */
void print_stack_display(const Stack *stack) {
  if (skin != SKIN_PLAIN) skin_print_stack(stack);
  else print_stack(stack, NULL);
}

/* The start of an item's line: its number, its type and, when the command
   before left it by name (labels.h), that name. A matrix has its colon hard
   against the type mark, as it always had. */
static void item_head(int i, const char *mark, const char *label, bool matrix) {
  if (label) printf("[%d] %s %s: ", i, mark, label);
  else printf(matrix ? "[%d] %s: " : "[%d] %s : ", i, mark);
}

void print_stack(const Stack* stack, char *title) {
  if (title) printf("%s\n",title);
  if (stack->top == -1) {
    printf("{}\n");
    return;
  }
  printf("\n");
  for (int i = 0; i <= stack->top; i++) {
    const char *label = label_of(stack, i);
    switch (stack->items[i].type) {
    case TYPE_REAL: {
      char b[64];
      item_head(i, "ℝ", label, false);
      printf("%s\n", fmt_real(stack->items[i].real, b, sizeof b));
      break;
    }
    case TYPE_COMPLEX:
      item_head(i, "ℂ", label, false);
      if (fixed_point)
	printf("(%.*f, %.*fi)\n",
	       print_precision, nz(GSL_REAL(stack->items[i].complex_val)),
	       print_precision, nz(GSL_IMAG(stack->items[i].complex_val)));
      else
	printf("(%.*g, %.*gi)\n",
	       print_precision, nz(GSL_REAL(stack->items[i].complex_val)),
	       print_precision, nz(GSL_IMAG(stack->items[i].complex_val)));
      break;
    case TYPE_DECIMAL: {
      char buf[DECNUMDIGITS + 48];
      if (fixed_point) dec_to_fixed(&stack->items[i].dec, print_precision, buf, sizeof buf);
      else dec_to_string(&stack->items[i].dec, buf, sizeof buf);
      item_head(i, "𝔻", label, false);
      printf("%s\n", buf);
      break;
    }
    case TYPE_STRING:
      item_head(i, "𝒮", label, false);
      printf("\"%s\"\n", stack->items[i].string);
      break;
    case TYPE_MATRIX_REAL:
      item_head(i, "Mℝ", label, true);
      printf("%zu x %zu matrix\n",
	     stack->items[i].matrix_real->size1,
	     stack->items[i].matrix_real->size2);
      break;
    case TYPE_MATRIX_COMPLEX:
      item_head(i, "Mℂ", label, true);
      printf("%zu x %zu matrix\n",
	     stack->items[i].matrix_complex->size1,
	     stack->items[i].matrix_complex->size2);
      break;
    }
  }
}

void print_matrix(Stack *stack) {
  stack_element a = check_top(stack);
  if (a.type == TYPE_MATRIX_REAL) print_real_matrix(a.matrix_real);
  if (a.type == TYPE_MATRIX_COMPLEX) print_complex_matrix(a.matrix_complex);
  return;
}

/* One cell. A matrix whose entries are all whole numbers (dates, counts,
   cash flows) prints them as integers; otherwise four decimals, or
   scientific notation for very large or very small entries. */
static void format_cell(char *buf, size_t n, double val, bool integral) {
  if (integral) snprintf(buf, n, "%.0f", nz(val));
  else if (fabs(val) > 1e5 || (fabs(val) > 0 && fabs(val) < 1e-4)) snprintf(buf, n, "%.4e", nz(val));
  else snprintf(buf, n, "%.4f", nz(val));
}

void print_real_matrix(const gsl_matrix* m) {
  size_t rows = m->size1;
  size_t cols = m->size2;

  int *col_width = calloc(cols, sizeof(*col_width));
  if (!col_width) {
    mm_error("print_real_matrix: out of memory\n");
    return;
  }

  bool integral = true;
  for (size_t i = 0; i < rows && integral; ++i)
    for (size_t j = 0; j < cols; ++j) {
      double v = gsl_matrix_get(m, i, j);
      if (!(v == floor(v) && fabs(v) < 1e15)) { integral = false; break; }
    }

  // Step 1: find max width per column
  for (size_t j = 0; j < cols; ++j) {
    col_width[j] = 0;
    for (size_t i = 0; i < rows; ++i) {
      char buf[64];
      format_cell(buf, sizeof buf, gsl_matrix_get(m, i, j), integral);
      int len = (int)strlen(buf);
      if (len > col_width[j]) col_width[j] = len;
    }
  }

  // Step 2: print each row
  for (size_t i = 0; i < rows; ++i) {
    printf("| ");
    for (size_t j = 0; j < cols; ++j) {
      char buf[64];
      format_cell(buf, sizeof buf, gsl_matrix_get(m, i, j), integral);
      printf("%*s ", col_width[j], buf);
    }
    printf("|\n");
  }
  free(col_width);
}

void print_complex_matrix(const gsl_matrix_complex* m) {
  size_t rows = m->size1;
  size_t cols = m->size2;

  int *col_width = calloc(cols, sizeof(*col_width));
  if (!col_width) {
    mm_error("print_real_matrix: out of memory\n");
    return;
  }

  // Step 1: find max width per column
  for (size_t j = 0; j < cols; ++j) {
    col_width[j] = 0;
    for (size_t i = 0; i < rows; ++i) {
      char buf[128];
      gsl_complex z = gsl_matrix_complex_get(m, i, j);
      double re = GSL_REAL(z);
      double im = GSL_IMAG(z);

      if ((fabs(re) > 1e5 || (fabs(re) > 0 && fabs(re) < 1e-4)) ||
	  (fabs(im) > 1e5 || (fabs(im) > 0 && fabs(im) < 1e-4))) {
	snprintf(buf, sizeof(buf), "(%.4e,%.4e)", nz(re), nz(im));
      } else {
	snprintf(buf, sizeof(buf), "(%.4f,%.4f)", nz(re), nz(im));
      }
      int len = (int)strlen(buf);
      if (len > col_width[j]) col_width[j] = len;
    }
  }

  // Step 2: print each row
  for (size_t i = 0; i < rows; ++i) {
    printf("| ");
    for (size_t j = 0; j < cols; ++j) {
      gsl_complex z = gsl_matrix_complex_get(m, i, j);
      double re = GSL_REAL(z);
      double im = GSL_IMAG(z);

      if ((fabs(re) > 1e5 || (fabs(re) > 0 && fabs(re) < 1e-4)) ||
	  (fabs(im) > 1e5 || (fabs(im) > 0 && fabs(im) < 1e-4))) {
	printf("%*s ", col_width[j], "");
	printf("(%.4e,%.4e)", nz(re), nz(im));
      } else {
	printf("%*s ", col_width[j], "");
	printf("(%.4f,%.4f)", nz(re), nz(im));
      }
    }
    printf("|\n");
  }
  free(col_width);
}


