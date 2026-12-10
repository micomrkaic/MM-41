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

#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <math.h>
#include "errors.h"
#include <gsl/gsl_complex.h>                // for GSL_IMAG, GSL_REAL, gsl_c...
#include <gsl/gsl_complex_math.h>           // for gsl_complex_rect
#include <gsl/gsl_matrix_complex_double.h>  // for gsl_matrix_complex_alloc
#include <gsl/gsl_matrix_double.h>          // for gsl_matrix_alloc, gsl_mat...
#include <stdbool.h>                        // for false, true
#include <stdio.h>                          // for fprintf, printf, sscanf
#include <stdlib.h>                         // for size_t, NULL, free
#include <string.h>                         // for strchr, strcmp, strdup
#include "stack.h"                          // for (anonymous struct)::(anon...
#include "registers.h"
#include "ops.h"                           // for MM41_MAX_CELLS                      // for registers, MAX_REG, Register

Register registers[MAX_REG] = {0};

stack_element copy_element(const stack_element* src) {
  stack_element copy;
  copy.type = src->type;

  switch (src->type) {
  case TYPE_REAL:
    copy.real = src->real;
    break;

  case TYPE_COMPLEX:
    copy.complex_val = src->complex_val;
    break;

  case TYPE_DECIMAL:
    copy.dec = src->dec;
    break;

  case TYPE_STRING:
    copy.string = xstrdup(src->string);
    break;

  case TYPE_MATRIX_REAL:
    if (src->matrix_real) {
      size_t r = src->matrix_real->size1;
      size_t c = src->matrix_real->size2;
      copy.matrix_real = gsl_matrix_alloc(r, c);
      gsl_matrix_memcpy(copy.matrix_real, src->matrix_real);
    } else {
      copy.matrix_real = NULL;
    }
    break;

  case TYPE_MATRIX_COMPLEX:
    if (src->matrix_complex) {
      size_t r = src->matrix_complex->size1;
      size_t c = src->matrix_complex->size2;
      copy.matrix_complex = gsl_matrix_complex_alloc(r, c);
      gsl_matrix_complex_memcpy(copy.matrix_complex, src->matrix_complex);
    } else {
      copy.matrix_complex = NULL;
    }
    break;
  }

  return copy;
}


void free_element(stack_element* el) {
  switch (el->type) {
  case TYPE_STRING:
    free(el->string);
    break;
  case TYPE_MATRIX_REAL:
    gsl_matrix_free(el->matrix_real);
    break;
  case TYPE_MATRIX_COMPLEX:
    gsl_matrix_complex_free(el->matrix_complex);
    break;
  default:
    break;
  }
  el->type = TYPE_REAL;
  el->real = 0.0;
}


/* ---- the named registers ------------------------------------------------ */

NamedRegister *named_registers = NULL;
int named_register_count = 0;
static int named_cap = 0;

bool register_name_ok(const char *name) {
  if (!(isalpha((unsigned char)name[0]) || name[0] == '_')) return false;
  size_t n = 0;
  for (const char *p = name; *p; p++, n++)
    if (!(isalnum((unsigned char)*p) || *p == '_' || *p == '.')) return false;
  return n < MAX_REG_NAME;
}

/* Where `name` is, or would go: its index, and whether it is there. */
static int named_find(const char *name, bool *found) {
  int lo = 0, hi = named_register_count;
  while (lo < hi) {
    int mid = (lo + hi) / 2;
    int c = strcmp(named_registers[mid].name, name);
    if (c == 0) { *found = true; return mid; }
    if (c < 0) lo = mid + 1; else hi = mid;
  }
  *found = false;
  return lo;
}

/* Store under a name, taking the value over. */
static void named_store(const char *name, stack_element value) {
  bool found;
  int at = named_find(name, &found);
  if (found) {
    free_element(&named_registers[at].value);
  } else {
    if (named_register_count == named_cap) {
      named_cap = named_cap ? 2 * named_cap : 16;
      named_registers = xrealloc(named_registers, (size_t)named_cap * sizeof *named_registers);
    }
    memmove(&named_registers[at + 1], &named_registers[at], (size_t)(named_register_count - at) * sizeof *named_registers);
    named_register_count++;
    memset(&named_registers[at], 0, sizeof named_registers[at]);
    snprintf(named_registers[at].name, sizeof named_registers[at].name, "%s", name);
  }
  named_registers[at].value = value;
}

static void named_remove(int at) {
  free_element(&named_registers[at].value);
  memmove(&named_registers[at], &named_registers[at + 1], (size_t)(named_register_count - at - 1) * sizeof *named_registers);
  named_register_count--;
}

/* The register an item on the stack names: a whole number 0..999, or a
   string that is a name. 0 and *index (numbered) or *name (named, pointing
   into the item) on success; -1 with the error reported. */
static int register_address(Stack *stack, const char *what, bool whole, int *index, const char **name) {
  *index = -1; *name = NULL;
  stack_element *a = &stack->items[stack->top];
  if (a->type == TYPE_STRING) {
    if (!register_name_ok(a->string))
      return mm_error("%s: \"%s\" cannot name a register (a letter, then letters, digits, _ and ., at most %d)", what, a->string, MAX_REG_NAME - 1);
    *name = a->string;
    return 0;
  }
  stack_coerce_real(stack, 0);
  a = &stack->items[stack->top];
  if (a->type != TYPE_REAL || (whole && a->real != floor(a->real)))
    return mm_error("%s: a register is a whole number, 0 to %d, or a name in quotes", what, MAX_REG - 1);
  if (!(a->real > -1 && a->real < MAX_REG) || (whole && a->real < 0))      /* rcl cuts a fraction off, as it always has; nan fails */
    return mm_error("%s: there is no register %g (they run from 0 to %d; a name in quotes makes one)", what, a->real, MAX_REG - 1);
  *index = (int)a->real;
  return 0;
}

/* value reg sto : store the value below the address, as on the HP. Both
   items are consumed; the register takes the value over, without a copy. */
void store_to_register(Stack* stack) {
  if (stack->top < 1) {
    mm_error("sto: need a value and a register on the stack (value n sto, value \"name\" sto)");
    return;
  }
  int index; const char *name;
  if (register_address(stack, "sto", true, &index, &name) != 0) return;
  stack_element value = stack->items[stack->top - 1];
  if (name) {
    named_store(name, value);                    /* may find no memory: the stack is still whole then */
    stack_element addr = stack->items[stack->top];
    stack->top -= 2;
    free_element(&addr);
    return;
  }
  if (registers[index].occupied) free_element(&registers[index].value);
  registers[index].value = value;                /* take ownership, no copy */
  registers[index].occupied = true;
  stack->top -= 2;                               /* the index is a real: nothing to free */
}

void recall_from_register(Stack* stack) {
  if (stack->top < 0) {
    mm_error("rcl: need a register on the stack (n rcl, \"name\" rcl)");
    return;
  }
  int index; const char *name;
  if (register_address(stack, "rcl", false, &index, &name) != 0) return;
  if (name) {
    bool found;
    int at = named_find(name, &found);
    if (!found) { mm_error("rcl: there is no register named \"%s\" (view regs lists them)", name); return; }
    stack_element copy = copy_element(&named_registers[at].value);
    free_element(&stack->items[stack->top]);
    stack->items[stack->top] = copy;
    return;
  }
  if (!registers[index].occupied) {
    mm_error("rcl: register %d is empty", index);
    return;
  }
  stack_element copy = copy_element(&registers[index].value);
  stack->items[stack->top] = copy;               /* in place of the index, a real */
}

/* reg clreg : empty one register. One that is empty already, or a name
   there is none of, is no error: the register is empty afterwards. */
void clear_register(Stack *stack) {
  if (stack->top < 0) { mm_error("clreg: need a register on the stack (n clreg, \"name\" clreg)"); return; }
  int index; const char *name;
  if (register_address(stack, "clreg", true, &index, &name) != 0) return;
  if (name) {
    bool found;
    int at = named_find(name, &found);
    if (found) named_remove(at);
  } else if (registers[index].occupied) {
    free_element(&registers[index].value);
    registers[index].occupied = false;
  }
  free_element(&stack->items[stack->top]);
  stack->top--;
}

/* pr: which registers are in use, in a few lines whatever their number. */
/* pr: one item of a list that wraps at the width of a terminal and stops
   after a few lines, so a thousand registers do not scroll the screen away */
#define PR_WIDTH 78
#define PR_LINES 6
static bool pr_item(const char *text, int *col, int *lines) {
  int len = (int)strlen(text);
  if (*col + 1 + len > PR_WIDTH) {
    if (*lines >= PR_LINES) { printf(" ...\n            (view regs lists them all)"); return false; }
    printf("\n           ");
    *col = 11; (*lines)++;
  }
  printf(" %s", text);
  *col += 1 + len;
  return true;
}

void show_registers_status(void) {
  int used = 0;
  for (int i = 0; i < MAX_REG; i++) used += registers[i].occupied;
  printf("Registers in use: %d of %d numbered, %d named\n", used, MAX_REG, named_register_count);
  if (used) {
    printf("  numbered:");
    int col = 11, lines = 1;
    for (int i = 0; i < MAX_REG; i++) {
      if (!registers[i].occupied) continue;
      int j = i;
      while (j + 1 < MAX_REG && registers[j + 1].occupied) j++;
      char item[32];
      if (j > i + 1) snprintf(item, sizeof item, "%d-%d", i, j);
      else snprintf(item, sizeof item, "%d", i), j = i;
      if (!pr_item(item, &col, &lines)) break;
      i = j;
    }
    printf("\n");
  }
  if (named_register_count) {
    printf("  named:   ");
    int col = 11, lines = 1;
    for (int i = 0; i < named_register_count; i++)
      if (!pr_item(named_registers[i].name, &col, &lines)) break;
    printf("\n");
  }
}

void init_registers(void) {
  for (int i = 0; i < MAX_REG; ++i) {
    registers[i].occupied = false;
    registers[i].value.type = TYPE_REAL;
    registers[i].value.real = 0.0;
  }
}

void free_all_registers(void) {
  for (int i = 0; i < MAX_REG; ++i) {
    if (registers[i].occupied) {
      free_element(&registers[i].value);  // deep free
      registers[i].occupied = false;
    }
  }
  for (int i = 0; i < named_register_count; i++) free_element(&named_registers[i].value);
  free(named_registers);
  named_registers = NULL;
  named_register_count = named_cap = 0;
}

/* One register's line in the file: REG <number or name> TYPE value. */
static void write_register(FILE *f, const char *address, stack_element *el) {
  fprintf(f, "REG %s ", address);
  switch (el->type) {
  case TYPE_REAL:
    fprintf(f, "REAL %.17g\n", el->real);
    break;
  case TYPE_COMPLEX:
    fprintf(f, "COMPLEX (%.17g,%.17g)\n", GSL_REAL(el->complex_val), GSL_IMAG(el->complex_val));
    break;
  case TYPE_DECIMAL: {
    char buf[DECNUMDIGITS + 16];
    dec_to_string(&el->dec, buf, sizeof buf);
    fprintf(f, "DECIMAL %s\n", buf);
    break;
  }
  case TYPE_STRING:
    fprintf(f, "STRING \"%s\"\n", el->string);
    break;
  case TYPE_MATRIX_REAL: {
    gsl_matrix* m = el->matrix_real;
    fprintf(f, "MATRIX_REAL %zu %zu", m->size1, m->size2);
    for (size_t k = 0; k < m->size1 * m->size2; ++k) fprintf(f, " %.17g", m->data[k]);
    fprintf(f, "\n");
    break;
  }
  case TYPE_MATRIX_COMPLEX: {
    gsl_matrix_complex* m = el->matrix_complex;
    fprintf(f, "MATRIX_COMPLEX %zu %zu", m->size1, m->size2);
    for (size_t r = 0; r < m->size1; ++r)
      for (size_t c = 0; c < m->size2; ++c) {
        gsl_complex z = gsl_matrix_complex_get(m, r, c);
        fprintf(f, " (%.17g,%.17g)", GSL_REAL(z), GSL_IMAG(z));
      }
    fprintf(f, "\n");     /* without it the next register shared this line and was lost on loading */
    break;
  }
  }
}

/* The registers as text, one a line; `heading` (comment lines) goes first.
   0 on success. */
int registers_write_file(const char* filename, const char *heading) {
  FILE* f = fopen(filename, "w");
  if (!f) return mm_perror("fopen");
  if (heading) fputs(heading, f);

  for (int i = 0; i < MAX_REG; ++i) {
    if (!registers[i].occupied) continue;
    char address[16];
    snprintf(address, sizeof address, "%d", i);
    write_register(f, address, &registers[i].value);
  }
  for (int i = 0; i < named_register_count; i++) write_register(f, named_registers[i].name, &named_registers[i].value);
  if (fclose(f) != 0) return mm_perror("fclose");
  return 0;
}

void save_registers_to_file(const char* filename) {
  if (registers_write_file(filename, NULL) == 0) printf("Registers saved to %s\n", filename);
}

/* One number at *p, which moves past it; false if there is none. */
static bool next_number(char **p, double *out) {
  char *end;
  *out = strtod(*p, &end);
  if (end == *p) return false;
  *p = end;
  return true;
}

/* The registers file is read line by line, and a line is taken only if
 * every part of it is there: the index in range, the type known, the sizes
 * of a matrix sane and as many values as they call for. Anything else is
 * skipped and counted. The file is the user's and may have been edited, cut
 * short by a full disk, or written by another version; the loader this
 * replaces trusted it, and a line it did not expect could crash the
 * calculator or make it ask for all the memory there is. Lines are of any
 * length (a 100 x 100 matrix is one line of some 200,000 characters, which
 * the old 4096-byte buffer cut into pieces). */
int registers_read_file(const char* filename) {
  FILE* f = fopen(filename, "r");
  if (!f) return mm_perror("fopen");

  // Clear all first
  free_all_registers();

  char *line = NULL;
  size_t cap = 0;
  int skipped = 0;
  while (getline(&line, &cap, f) != -1) {
    char *p = line;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '\0' || *p == '\n' || *p == '\r' || *p == '#') continue;

    int index = -1, used = 0;
    char address[64], type[32];
    if (sscanf(p, "REG %63s %31s%n", address, type, &used) != 2) { skipped++; continue; }
    if (isdigit((unsigned char)address[0])) {          /* a number: all digits, in range */
      char *end;
      long v = strtol(address, &end, 10);
      if (*end || v < 0 || v >= MAX_REG) { skipped++; continue; }
      index = (int)v;
    } else if (!register_name_ok(address)) { skipped++; continue; }
    p += used;

    stack_element el;
    memset(&el, 0, sizeof el);
    bool ok = false;
    if (strcmp(type, "REAL") == 0) {
      el.type = TYPE_REAL;
      ok = next_number(&p, &el.real);
    } else if (strcmp(type, "COMPLEX") == 0) {
      double re, im;
      ok = sscanf(p, " (%lf,%lf)", &re, &im) == 2;
      el.type = TYPE_COMPLEX;
      if (ok) el.complex_val = gsl_complex_rect(re, im);
    } else if (strcmp(type, "DECIMAL") == 0) {
      char buf[128];
      ok = sscanf(p, "%127s", buf) == 1 && dec_from_string(&el.dec, buf) == 0;
      el.type = TYPE_DECIMAL;
    } else if (strcmp(type, "STRING") == 0) {
      char* start = strchr(p, '"');
      char* end = strrchr(p, '"');
      if (start && end && end > start) {
        *end = '\0';
        el.type = TYPE_STRING;
        el.string = strdup(start + 1);
        ok = el.string != NULL;
      }
    } else if (strcmp(type, "MATRIX_REAL") == 0 || strcmp(type, "MATRIX_COMPLEX") == 0) {
      bool cplx = type[7] == 'C';
      double r, c;
      if (next_number(&p, &r) && next_number(&p, &c) && r >= 1 && c >= 1 && r == floor(r) && c == floor(c)
          && r * c <= (double)MM41_MAX_CELLS) {
        size_t rows = (size_t)r, cols = (size_t)c, n = rows * cols, i = 0;
        if (!cplx) {
          gsl_matrix *m = gsl_matrix_alloc(rows, cols);
          if (m) {
            for (; i < n; i++) { double v; if (!next_number(&p, &v)) break; gsl_matrix_set(m, i / cols, i % cols, v); }
            if (i == n) { el.type = TYPE_MATRIX_REAL; el.matrix_real = m; ok = true; } else gsl_matrix_free(m);
          }
        } else {
          gsl_matrix_complex *m = gsl_matrix_complex_alloc(rows, cols);
          if (m) {
            for (; i < n; i++) {
              double re, im; int len = 0;
              if (sscanf(p, " (%lf,%lf)%n", &re, &im, &len) != 2 || len == 0) break;
              p += len;
              gsl_matrix_complex_set(m, i / cols, i % cols, gsl_complex_rect(re, im));
            }
            if (i == n) { el.type = TYPE_MATRIX_COMPLEX; el.matrix_complex = m; ok = true; } else gsl_matrix_complex_free(m);
          }
        }
      }
    }
    if (!ok) { skipped++; continue; }

    if (index < 0) { named_store(address, el); continue; }                  /* the same register twice: the last one stays */
    if (registers[index].occupied) free_element(&registers[index].value);
    registers[index].value = el;
    registers[index].occupied = true;
  }
  free(line);
  fclose(f);
  if (skipped) mm_error("%d line%s of %s could not be read and %s skipped", skipped, skipped == 1 ? "" : "s", filename, skipped == 1 ? "was" : "were");
  return skipped;
}

void load_registers_from_file(const char* filename) {
  if (registers_read_file(filename) >= 0) printf("Registers loaded from %s\n", filename);
}

void find_first_free_register(Stack *stack) {
  for (int i = 0; i < MAX_REG; ++i) {
    if (!registers[i].occupied) {
      push_real(stack,(double)i);
      return;
    }
  }
  mm_error("ffr: all %d numbered registers are in use", MAX_REG);
}

/* ---- view regs, edit regs ---------------------------------------------------------- */

#include "viewedit.h"
#include "print_fun.h"

/* One line of a register's value, cut to `width` characters. */
static void value_preview(const stack_element *el, char *out, size_t n, int width) {
  char a[64], b[64];
  ViewBuf v = {0};
  switch (el->type) {
  case TYPE_REAL: viewbuf_printf(&v, "%s", format_real_display(el->real, a, sizeof a)); break;
  case TYPE_COMPLEX:
    viewbuf_printf(&v, "(%s,%s)", format_real_display(GSL_REAL(el->complex_val), a, sizeof a),
                   format_real_display(GSL_IMAG(el->complex_val), b, sizeof b));
    break;
  case TYPE_DECIMAL: { char d[DECNUMDIGITS + 16]; dec_to_string(&el->dec, d, sizeof d); viewbuf_printf(&v, "%s", d); break; }
  case TYPE_STRING: viewbuf_printf(&v, "\"%s\"", el->string); break;
  case TYPE_MATRIX_REAL: {
    const gsl_matrix *m = el->matrix_real;
    viewbuf_printf(&v, "%zu x %zu  [", m->size1, m->size2);
    for (size_t i = 0; i < m->size1 && v.len < (size_t)width + 8; i++) {
      if (i) viewbuf_printf(&v, ";");
      for (size_t j = 0; j < m->size2 && v.len < (size_t)width + 8; j++)
        viewbuf_printf(&v, "%s%s", j || i ? " " : "", format_real_display(gsl_matrix_get(m, i, j), a, sizeof a));
    }
    viewbuf_printf(&v, "]");
    break;
  }
  case TYPE_MATRIX_COMPLEX: {
    const gsl_matrix_complex *m = el->matrix_complex;
    viewbuf_printf(&v, "%zu x %zu  [", m->size1, m->size2);
    for (size_t i = 0; i < m->size1 && v.len < (size_t)width + 8; i++) {
      if (i) viewbuf_printf(&v, ";");
      for (size_t j = 0; j < m->size2 && v.len < (size_t)width + 8; j++) {
        gsl_complex z = gsl_matrix_complex_get(m, i, j);
        viewbuf_printf(&v, "%s(%s,%s)", j || i ? " " : "", format_real_display(GSL_REAL(z), a, sizeof a),
                       format_real_display(GSL_IMAG(z), b, sizeof b));
      }
    }
    viewbuf_printf(&v, "]");
    break;
  }
  }
  /* cut on a character boundary, with a mark that it was cut */
  size_t chars = 0, i = 0;
  const char *t = v.s ? v.s : "";
  while (t[i] && chars < (size_t)width) { i++; while (((unsigned char)t[i] & 0xC0) == 0x80) i++; chars++; }
  if (t[i] && el->type != TYPE_STRING) {         /* numbers are cut between two of them, not through one */
    while (i > 0 && t[i - 1] != ' ' && t[i - 1] != ';') i--;
    while (i > 0 && t[i - 1] == ' ') i--;
  }
  if (t[i]) snprintf(out, n, "%.*s ...", (int)i, t);
  else snprintf(out, n, "%s", t);
  viewbuf_free(&v);
}

static const char *type_word(int type) {
  switch (type) {
  case TYPE_REAL: return "real";
  case TYPE_COMPLEX: return "complex";
  case TYPE_DECIMAL: return "decimal";
  case TYPE_STRING: return "string";
  case TYPE_MATRIX_REAL: return "matrix";
  case TYPE_MATRIX_COMPLEX: return "cmatrix";
  }
  return "?";
}

/* The registers in use as a table: number or name, type, value (a long
   value is cut; reg rcl view shows a matrix in full). With a prefix, the
   named ones that begin with it. */
int view_registers(const char *prefix) {
  size_t pl = prefix ? strlen(prefix) : 0;
  int numbered = 0, named = 0, width = 3;
  if (!pl) for (int i = 0; i < MAX_REG; i++) numbered += registers[i].occupied;
  for (int i = 0; i < named_register_count; i++) {
    if (pl && strncmp(named_registers[i].name, prefix, pl) != 0) continue;
    named++;
    int l = (int)strlen(named_registers[i].name);
    if (l > width) width = l;
  }
  if (!numbered && !named) {
    if (pl) printf("no register has a name that begins with %s\n", prefix);
    else printf("no register is in use (x n sto stores one, x \"name\" sto a named one)\n");
    return 0;
  }
  ViewBuf b = {0};
  char title[160];
  if (pl) snprintf(title, sizeof title, "%d register%s with a name beginning %s", named, named == 1 ? "" : "s", prefix);
  else snprintf(title, sizeof title, "%d numbered and %d named register%s in use; reg rcl view shows a matrix in full",
                numbered, named, named == 1 ? "" : "s");
  viewbuf_printf(&b, "%-*s  type     value\n", width, "reg");
  char val[512];
  if (!pl)
    for (int i = 0; i < MAX_REG; i++) {
      if (!registers[i].occupied) continue;
      value_preview(&registers[i].value, val, sizeof val, 64);
      viewbuf_printf(&b, "%3d%*s  %-7s  %s\n", i, width - 3, "", type_word(registers[i].value.type), val);
    }
  for (int i = 0; i < named_register_count; i++) {
    if (pl && strncmp(named_registers[i].name, prefix, pl) != 0) continue;
    value_preview(&named_registers[i].value, val, sizeof val, 64);
    viewbuf_printf(&b, "%-*s  %-7s  %s\n", width, named_registers[i].name, type_word(named_registers[i].value.type), val);
  }
  view_show(title, b.s, 1, width + 2, 8);
  viewbuf_free(&b);
  return 0;
}

static const char regs_help[] =
  "# MM-41: the registers. One per line:  REG n TYPE value   or   REG name TYPE value\n"
  "#   REG 0 REAL 2.5            REG 1 STRING \"text\"         REG 2 COMPLEX (1,2)\n"
  "#   REG 3 DECIMAL 0.10        REG 4 MATRIX_REAL rows cols v v v ...   (row by row)\n"
  "#   REG rate REAL 4.5         REG 5 MATRIX_COMPLEX rows cols (re,im) (re,im) ...\n"
  "# n runs from 0 to 999; a name is a letter, then letters, digits, _ and . (loan.rate).\n"
  "# Delete a line to clear that register; add one to fill it.\n"
  "# Lines starting with # are ignored. Save and quit to store them; quit your editor\n"
  "# with an error (vim :cq) to leave the registers as they were.\n";

/* The registers in your editor, in the form saveregs writes. A text that
   cannot be read back whole changes nothing and is kept. */
int edit_registers(void) {
  char *dir = edit_make_dir("edit regs");
  if (!dir) return -1;
  char *path = edit_path(dir, "registers.txt");
  char *orig = edit_path(dir, "registers-before.txt");
  int rc = -1;
  bool keep = false;
  if (registers_write_file(orig, NULL) == 0 && registers_write_file(path, regs_help) == 0) {
    int ran = edit_run("edit regs", path);
    if (ran > 0) { printf("edit regs: the editor reported a failure; nothing was changed\n"); rc = 0; }
    else if (ran == 0) {
      int skipped = registers_read_file(path);
      if (skipped != 0) {
        long errs = error_count;
        registers_read_file(orig);               /* as they were */
        error_count = errs;
        fprintf(stderr, "  no register was changed; your text is kept in %s\n", path);
        keep = true;
      } else {
        int used = named_register_count;
        for (int i = 0; i < MAX_REG; i++) used += registers[i].occupied;
        printf("%d register%s in use\n", used, used == 1 ? "" : "s");
        rc = 0;
      }
    }
  }
  unlink(orig);
  free(orig);
  edit_cleanup(dir, path, keep);
  return rc;
}
