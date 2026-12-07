/*
 * This file is part of MM-41
 *
 * MM-41 is free software: you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option) any later
 * version. See <https://www.gnu.org/licenses/>.
 */

/* view and edit.

   view shows what is on top of the stack in full: a matrix as a table with
   its rows and columns numbered, through the pager when it is taller or
   wider than the screen (less holds the numbering in place and scrolls
   sideways). edit hands a matrix to your own editor as a text table, one
   row per line, and reads it back when the editor is closed; edit new
   starts from nothing, edit words and edit <name> do the same for the user
   words. The registers module adds view regs and edit regs with the
   helpers exported here.

   Nothing is full-screen and nothing is a second user interface: the pager
   and the editor are the ones the user already has. Without a terminal a
   table is simply printed, which is also what the browser build does; it has
   no editor to run. */

#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE            /* macOS: mkdtemp and the window size are not shown to plain POSIX */
#include "viewedit.h"
#include "errors.h"
#include "globals.h"
#include "lexer.h"
#include "ops.h"
#include "print_fun.h"
#include "words.h"
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <gsl/gsl_complex.h>
#include <gsl/gsl_complex_math.h>
#include <gsl/gsl_matrix.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

/* ---- a growing text ------------------------------------------------------ */

void viewbuf_printf(ViewBuf *b, const char *fmt, ...) {
  va_list ap, ap2;
  va_start(ap, fmt);
  va_copy(ap2, ap);
  int need = vsnprintf(NULL, 0, fmt, ap);
  va_end(ap);
  if (need < 0) { va_end(ap2); return; }
  if (b->len + (size_t)need + 1 > b->cap) {
    size_t cap = b->cap ? b->cap : 1024;
    while (b->len + (size_t)need + 1 > cap) cap *= 2;
    b->s = xrealloc(b->s, cap);
    b->cap = cap;
  }
  vsnprintf(b->s + b->len, (size_t)need + 1, fmt, ap2);
  va_end(ap2);
  b->len += (size_t)need;
}

void viewbuf_free(ViewBuf *b) { free(b->s); b->s = NULL; b->len = b->cap = 0; }

/* ---- the pager ------------------------------------------------------------- */

static void screen_size(int *rows, int *cols) {
  *rows = 24; *cols = 80;
#ifdef TIOCGWINSZ
  struct winsize ws;
  if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 0 && ws.ws_col > 0) { *rows = ws.ws_row; *cols = ws.ws_col; }
#endif
}

/* lines and the widest line (in characters, not bytes) of a text */
static void text_extent(const char *t, int *lines, int *width) {
  int w = 0;
  *lines = 0; *width = 0;
  for (const char *p = t; *p; p++) {
    if (*p == '\n') { (*lines)++; if (w > *width) *width = w; w = 0; }
    else if (((unsigned char)*p & 0xC0) != 0x80) w++;
  }
  if (w) { (*lines)++; if (w > *width) *width = w; }
}

/* The version of less, 0 if it is something else: 600 and later can hold
   header lines and columns in place. */
static int less_version(const char *pager) {
  char cmd[512];
  if (strchr(pager, '\'')) return 0;
  snprintf(cmd, sizeof cmd, "'%s' --version 2>/dev/null", pager);
  FILE *f = popen(cmd, "r");
  if (!f) return 0;
  char line[256] = "";
  int v = 0;
  if (fgets(line, sizeof line, f) && strncmp(line, "less ", 5) == 0) v = atoi(line + 5);
  pclose(f);
  return v;
}

static int run_pager_on(const char *path, const char *title, int header_lines, int header_cols, int shift) {
  const char *pager = getenv("PAGER");
  if (!pager || !*pager) pager = "less";
  const char *base = strrchr(pager, '/');
  base = base ? base + 1 : pager;
  bool is_less = strcmp(base, "less") == 0;
  char header[64] = "", shiftopt[32], prompt[400];
  if (is_less && less_version(pager) >= 600) snprintf(header, sizeof header, "--header=%d,%d", header_lines, header_cols);
  snprintf(shiftopt, sizeof shiftopt, "-#%d", shift > 0 ? shift : 8);
  /* the title as the prompt; ? : . % and \ mean something to less there */
  size_t k = (size_t)snprintf(prompt, sizeof prompt, "-Ps");
  for (const char *t = title; *t && *t != '\n' && *t != ',' && *t != ';' && k + 3 < sizeof prompt - 48; t++) {
    if (strchr("?:.%\\", *t)) prompt[k++] = '\\';
    prompt[k++] = *t;
  }
  snprintf(prompt + k, sizeof prompt - k, "  (arrows scroll, q returns)");
  fflush(stdout);
  pid_t pid = fork();
  if (pid < 0) return -1;
  if (pid == 0) {
    if (is_less) {
      if (header[0]) execlp(pager, pager, "-S", "-R", shiftopt, prompt, header, path, (char *)NULL);
      execlp(pager, pager, "-S", "-R", shiftopt, prompt, path, (char *)NULL);
    } else {
      execlp(pager, pager, path, (char *)NULL);
    }
    execlp("more", "more", path, (char *)NULL);
    _exit(127);
  }
  int status = 0;
  waitpid(pid, &status, 0);
  return WIFEXITED(status) && WEXITSTATUS(status) != 127 ? 0 : -1;
}

void view_show(const char *title, const char *table, int header_lines, int header_cols, int shift) {
  int lines, width, rows, cols;
  text_extent(table, &lines, &width);
  screen_size(&rows, &cols);
  bool terminal = isatty(STDOUT_FILENO) && isatty(STDIN_FILENO);
#ifdef __EMSCRIPTEN__
  terminal = false;                              /* the page scrolls; there is no pager to run */
#endif
  if (terminal && (lines > rows - 4 || width > cols)) {
    const char *pager = getenv("PAGER");
    const char *base = pager && *pager ? (strrchr(pager, '/') ? strrchr(pager, '/') + 1 : pager) : "less";
    bool is_less = strcmp(base, "less") == 0;
    char *dir = edit_make_dir("view");
    if (dir) {
      char *path = edit_path(dir, "view.txt");
      FILE *f = fopen(path, "w");
      int shown = -1;
      if (f) {
        if (!is_less) fprintf(f, "%s\n", title);     /* less shows the title as its prompt */
        fputs(table, f);
        if (fclose(f) == 0) shown = run_pager_on(path, title, header_lines, header_cols, shift);
      }
      edit_cleanup(dir, path, false);
      if (shown == 0) return;
    }
  }
  printf("%s\n", title);
  fputs(table, stdout);
}

/* ---- the editor --------------------------------------------------------------- */

char *edit_make_dir(const char *what) {
  const char *tmp = getenv("TMPDIR");
  if (!tmp || !*tmp) tmp = "/tmp";
  size_t n = strlen(tmp) + 32;
  char *dir = xmalloc(n);
  snprintf(dir, n, "%s/mm41-XXXXXX", tmp);
  if (!mkdtemp(dir)) { mm_error("%s: cannot make a directory in %s (%s)", what, tmp, strerror(errno)); free(dir); return NULL; }
  return dir;
}

char *edit_path(const char *dir, const char *name) {
  size_t n = strlen(dir) + strlen(name) + 2;
  char *p = xmalloc(n);
  snprintf(p, n, "%s/%s", dir, name);
  return p;
}

/* The directory is ours alone, so everything in it goes: the file, and the
   backup or swap file an editor may have left beside it (matrix.txt~). */
void edit_cleanup(char *dir, char *path, bool keep) {
  if (!keep && dir) {
    DIR *d = opendir(dir);
    if (d) {
      struct dirent *ent;
      while ((ent = readdir(d)) != NULL) {
        if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, "..")) continue;
        char *p = edit_path(dir, ent->d_name);
        unlink(p);
        free(p);
      }
      closedir(d);
    }
    rmdir(dir);
  }
  free(path);
  free(dir);
}

int edit_run(const char *what, const char *path) {
#ifdef __EMSCRIPTEN__
  (void)path;
  return mm_error("%s: there is no editor to run in the browser", what);
#else
  const char *ed = getenv("VISUAL");
  if (!ed || !*ed) ed = getenv("EDITOR");
  if (!ed || !*ed) {
    if (!(isatty(STDIN_FILENO) && isatty(STDOUT_FILENO)))
      return mm_error("%s: no editor: set EDITOR (or VISUAL) to the one you use", what);
    ed = "vi";
  }
  /* the editor may be a command with arguments ("emacsclient -t"), so the
     shell splits it; the file goes in as $1 and needs no quoting */
  size_t n = strlen(ed) + 8;
  char *cmd = xmalloc(n);
  snprintf(cmd, n, "%s \"$1\"", ed);
  fflush(stdout);
  pid_t pid = fork();
  if (pid < 0) { free(cmd); return mm_error("%s: cannot start the editor (%s)", what, strerror(errno)); }
  if (pid == 0) {
    execl("/bin/sh", "sh", "-c", cmd, "sh", path, (char *)NULL);
    _exit(127);
  }
  free(cmd);
  int status = 0;
  waitpid(pid, &status, 0);
  if (WIFEXITED(status) && WEXITSTATUS(status) == 127) return mm_error("%s: cannot run the editor '%s'", what, ed);
  if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) return 1;
  return 0;
#endif
}

/* ---- view -------------------------------------------------------------------------- */

static bool all_integral(const gsl_matrix *m) {
  for (size_t i = 0; i < m->size1; i++)
    for (size_t j = 0; j < m->size2; j++) {
      double v = gsl_matrix_get(m, i, j);
      if (!(v == floor(v) && fabs(v) < 1e15)) return false;
    }
  return true;
}

static void cell_real(char *buf, size_t n, double v, bool integral) {
  if (integral) snprintf(buf, n, "%.0f", v == 0 ? 0.0 : v);
  else format_real_display(v, buf, n);
}

static void cell_complex(char *buf, size_t n, gsl_complex z) {
  char re[64], im[64];
  format_real_display(GSL_REAL(z), re, sizeof re);
  format_real_display(GSL_IMAG(z), im, sizeof im);
  snprintf(buf, n, "(%s,%s)", re, im);
}

static int digits_of(size_t n) { int d = 1; while (n >= 10) { n /= 10; d++; } return d; }

/* The table: a line of column numbers, then the rows, each led by its
   number. Every column has the same width, so that the pager can scroll a
   column at a time. *lead gets the width of the row-number column and
   *step that of one column. */
static void matrix_table(ViewBuf *b, const gsl_matrix *mr, const gsl_matrix_complex *mc, int *lead, int *step) {
  size_t rows = mr ? mr->size1 : mc->size1, cols = mr ? mr->size2 : mc->size2;
  bool integral = mr && all_integral(mr);
  char cell[160];
  int w = digits_of(cols - 1);
  for (size_t i = 0; i < rows; i++)
    for (size_t j = 0; j < cols; j++) {
      if (mr) cell_real(cell, sizeof cell, gsl_matrix_get(mr, i, j), integral);
      else cell_complex(cell, sizeof cell, gsl_matrix_complex_get(mc, i, j));
      int len = (int)strlen(cell);
      if (len > w) w = len;
    }
  *lead = digits_of(rows - 1) + 1;
  *step = w + 2;
  viewbuf_printf(b, "%*s", *lead, "");
  for (size_t j = 0; j < cols; j++) viewbuf_printf(b, "  %*zu", w, j);
  viewbuf_printf(b, "\n");
  for (size_t i = 0; i < rows; i++) {
    viewbuf_printf(b, "%*zu ", *lead - 1, i);
    for (size_t j = 0; j < cols; j++) {
      if (mr) cell_real(cell, sizeof cell, gsl_matrix_get(mr, i, j), integral);
      else cell_complex(cell, sizeof cell, gsl_matrix_complex_get(mc, i, j));
      viewbuf_printf(b, "  %*s", w, cell);
    }
    viewbuf_printf(b, "\n");
  }
}

int op_view(Stack *stack) {
  if (stack->top < 0) return mm_error("view: the stack is empty (view regs shows the registers)");
  const stack_element *e = &stack->items[stack->top];
  if (e->type == TYPE_MATRIX_REAL || e->type == TYPE_MATRIX_COMPLEX) {
    ViewBuf b = {0};
    int lead, step;
    bool real = e->type == TYPE_MATRIX_REAL;
    size_t rows = real ? e->matrix_real->size1 : e->matrix_complex->size1;
    size_t cols = real ? e->matrix_real->size2 : e->matrix_complex->size2;
    char title[96];
    snprintf(title, sizeof title, "%zu x %zu %s matrix, rows and columns numbered from 0", rows, cols, real ? "real" : "complex");
    matrix_table(&b, real ? e->matrix_real : NULL, real ? NULL : e->matrix_complex, &lead, &step);
    view_show(title, b.s, 1, lead, step);
    viewbuf_free(&b);
  } else {
    print_top_plain(stack);                     /* a number or a string: in full */
  }
  skip_stack_printing = true;
  return 0;
}

/* ---- the matrix as text, and back ------------------------------------------------------- */

/* The shortest decimal that reads back as the same double. */
static void exact(char *buf, size_t n, double v) {
  for (int p = 15; p <= 17; p++) {
    snprintf(buf, n, "%.*g", p, v);
    if (strtod(buf, NULL) == v || isnan(v)) return;
  }
}

static void exact_cell(char *buf, size_t n, const gsl_matrix *mr, const gsl_matrix_complex *mc, size_t i, size_t j) {
  if (mr) { exact(buf, n, gsl_matrix_get(mr, i, j)); return; }
  gsl_complex z = gsl_matrix_complex_get(mc, i, j);
  char re[40], im[40];
  exact(re, sizeof re, GSL_REAL(z));
  exact(im, sizeof im, GSL_IMAG(z));
  snprintf(buf, n, "(%s,%s)", re, im);
}

static const char matrix_help[] =
  "# One row per line; numbers separated by spaces, tabs or commas; complex: (re,im).\n"
  "# The calculator's own form, [1 2 3; 4 5 6], is read as well.\n"
  "# Change, add or delete rows and columns: every row needs the same count of numbers.\n"
  "# Lines starting with # are ignored. Save and quit to put the matrix on the stack;\n"
  "# empty the file, or quit your editor with an error (vim :cq), to leave things as they were.\n";

static int write_matrix_file(const char *path, const gsl_matrix *mr, const gsl_matrix_complex *mc) {
  FILE *f = fopen(path, "w");
  if (!f) return mm_perror(path);
  if (!mr && !mc) {
    fprintf(f, "# MM-41: a new matrix.\n%s", matrix_help);
    return fclose(f) == 0 ? 0 : mm_perror(path);
  }
  size_t rows = mr ? mr->size1 : mc->size1, cols = mr ? mr->size2 : mc->size2;
  fprintf(f, "# MM-41: a %zu x %zu %s matrix.\n%s", rows, cols, mr ? "real" : "complex", matrix_help);
  int *w = xmalloc(cols * sizeof *w);
  char cell[96];
  for (size_t j = 0; j < cols; j++) {
    w[j] = 1;
    for (size_t i = 0; i < rows; i++) {
      exact_cell(cell, sizeof cell, mr, mc, i, j);
      int len = (int)strlen(cell);
      if (len > w[j]) w[j] = len;
    }
  }
  for (size_t i = 0; i < rows; i++) {
    for (size_t j = 0; j < cols; j++) {
      exact_cell(cell, sizeof cell, mr, mc, i, j);
      fprintf(f, "%s%*s", j ? "  " : "", w[j], cell);
    }
    fputc('\n', f);
  }
  free(w);
  return fclose(f) == 0 ? 0 : mm_perror(path);
}

/* Read the table back. 0 and *re (and *im if any number was complex) on
   success; 1 if the file holds no numbers; -1 with the error reported. */
static bool read_was_literal;      /* the last text read used the bracket form, which readmat does not know */

static int read_matrix_file(const char *what, const char *path, gsl_matrix **out_r, gsl_matrix_complex **out_c) {
  *out_r = NULL; *out_c = NULL;
  FILE *f = fopen(path, "r");
  if (!f) return mm_error("%s: cannot read %s back (%s)", what, path, strerror(errno));
  double *re = NULL, *im = NULL;
  size_t n = 0, cap = 0, cols = 0, rows = 0;
  bool any_complex = false;
  char *line = NULL; size_t lcap = 0;
  long lineno = 0;
  int rc = 0;
  /* The calculator's own way of writing a matrix, [1 2 3; 4 5 6], is what a
     hand goes to first, so it is read too: with a bracket anywhere in the
     text the brackets are punctuation and a semicolon ends a row. Without
     one a semicolon separates numbers, as in a table from a spreadsheet. */
  bool literal = false;
  read_was_literal = false;
  while (getline(&line, &lcap, f) != -1) {
    const char *p = line;
    while (*p == ' ' || *p == '\t') p++;
    if (*p != '#' && (strchr(p, '[') || strchr(p, ']'))) { literal = true; break; }
  }
  read_was_literal = literal;
  rewind(f);
#define END_ROW() do { \
    if (k > 0) { \
      if (cols == 0) cols = k; \
      else if (k != cols) rc = mm_error("%s: line %ld: a row of %zu number%s, the first row has %zu", what, lineno, k, k == 1 ? "" : "s", cols); \
      rows++; k = 0; \
    } } while (0)
  while (rc == 0 && getline(&line, &lcap, f) != -1) {
    lineno++;
    char *p = line;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '#' || *p == '\0' || *p == '\n' || *p == '\r') continue;
    size_t k = 0;
    for (;;) {
      while (*p && (isspace((unsigned char)*p) || *p == ',' || *p == ';' || (literal && (*p == '[' || *p == ']')))) {
        if (literal && *p == ';') { END_ROW(); if (rc != 0) break; }
        p++;
      }
      if (rc != 0 || !*p) break;
      double a = 0, b = 0;
      char *end;
      if (*p == '(') {
        a = strtod(p + 1, &end);
        char *q = end;
        while (*q == ' ') q++;
        if (end == p + 1 || *q != ',') { rc = mm_error("%s: line %ld: a complex number is written (re,im)", what, lineno); break; }
        b = strtod(q + 1, &end);
        char *r = end;
        while (*r == ' ') r++;
        if (end == q + 1 || *r != ')') { rc = mm_error("%s: line %ld: a complex number is written (re,im)", what, lineno); break; }
        end = r + 1;
        any_complex = true;
      } else {
        a = strtod(p, &end);
        if (end == p || (*end && !isspace((unsigned char)*end) && *end != ',' && *end != ';' && !(literal && (*end == ']' || *end == '[')))) {
          char word[24]; int wl = 0;
          while (p[wl] && !isspace((unsigned char)p[wl]) && !(literal && (p[wl] == ']' || p[wl] == ';')) && wl < 20) { word[wl] = p[wl]; wl++; }
          word[wl] = '\0';
          rc = mm_error("%s: line %ld: '%s' is not a number (numbers only: no words, no arithmetic)", what, lineno, word);
          break;
        }
      }
      if (n == cap) {
        cap = cap ? 2 * cap : 256;
        if (cap > (size_t)MM41_MAX_CELLS * 2) { rc = mm_error("%s: more than %ld numbers", what, MM41_MAX_CELLS); break; }
        re = xrealloc(re, cap * sizeof *re);
        im = xrealloc(im, cap * sizeof *im);
      }
      re[n] = a; im[n] = b; n++; k++;
      p = end;
    }
    if (rc == 0) END_ROW();
  }
#undef END_ROW
  free(line);
  fclose(f);
  if (rc == 0 && n == 0) rc = 1;
  if (rc == 0 && n > (size_t)MM41_MAX_CELLS) rc = mm_error("%s: more than %ld numbers", what, MM41_MAX_CELLS);
  if (rc == 0) {
    if (any_complex) {
      gsl_matrix_complex *m = gsl_matrix_complex_alloc(rows, cols);
      if (!m) rc = mm_error("%s: out of memory", what);
      else { for (size_t i = 0; i < n; i++) gsl_matrix_complex_set(m, i / cols, i % cols, gsl_complex_rect(re[i], im[i])); *out_c = m; }
    } else {
      gsl_matrix *m = gsl_matrix_alloc(rows, cols);
      if (!m) rc = mm_error("%s: out of memory", what);
      else { for (size_t i = 0; i < n; i++) gsl_matrix_set(m, i / cols, i % cols, re[i]); *out_r = m; }
    }
  }
  free(re); free(im);
  return rc;
}

/* The round trip. `had` is the matrix being edited (to be replaced), or
   neither for edit new. */
static int edit_matrix(Stack *stack, const char *what, bool have_one) {
  const gsl_matrix *mr = NULL; const gsl_matrix_complex *mc = NULL;
  if (have_one) {
    const stack_element *e = &stack->items[stack->top];
    if (e->type == TYPE_MATRIX_REAL) mr = e->matrix_real; else mc = e->matrix_complex;
  }
  char *dir = edit_make_dir(what);
  if (!dir) return -1;
  char *path = edit_path(dir, "matrix.txt");
  if (write_matrix_file(path, mr, mc) != 0) { edit_cleanup(dir, path, false); return -1; }
  int ran = edit_run(what, path);
  if (ran != 0) {
    edit_cleanup(dir, path, false);
    if (ran > 0) printf("%s: the editor reported a failure; nothing was changed\n", what);
    return ran < 0 ? -1 : 0;
  }
  gsl_matrix *nr; gsl_matrix_complex *nc;
  int rc = read_matrix_file(what, path, &nr, &nc);
  if (rc < 0) {
    fprintf(stderr, "  nothing was changed; your text is kept in %s\n", path);
    if (!read_was_literal) fprintf(stderr, "  (put it right and \"%s\" readmat reads it)\n", path);
    edit_cleanup(dir, path, true);
    return -1;
  }
  edit_cleanup(dir, path, false);
  if (rc == 1) { printf("%s: no numbers in the file; nothing was changed\n", what); return 0; }
  if (have_one) { stack_element old = pop(stack); stack_element_free(&old); }
  if (nr) push_matrix_real(stack, nr); else push_matrix_complex(stack, nc);
  return 0;
}

int op_edit(Stack *stack) {
  if (stack->top < 0)
    return mm_error("edit: the stack is empty: edit new starts a matrix, edit regs and edit words open the registers and the words");
  int t = stack->items[stack->top].type;
  if (t != TYPE_MATRIX_REAL && t != TYPE_MATRIX_COMPLEX)
    return mm_error("edit: the top of the stack is not a matrix (edit new starts one; edit regs, edit words, edit <name>)");
  return edit_matrix(stack, "edit", true);
}

int op_editnew(Stack *stack) { return edit_matrix(stack, "edit new", false); }

/* ---- the words ------------------------------------------------------------------------------- */

static const char words_help[] =
  "# One word per line: its name, then its body (no colon and no semicolon).\n"
  "# Change, add or delete lines. Lines starting with # are ignored. Save and quit to\n"
  "# define them; quit your editor with an error (vim :cq) to leave things as they were.\n"
  "# The words are kept for this session; savewords writes them to user_words.txt.\n";

int op_editwords(Stack *stack) {
  (void)stack;
  char *dir = edit_make_dir("edit words");
  if (!dir) return -1;
  char *path = edit_path(dir, "words.txt");
  char *orig = edit_path(dir, "words-before.txt");
  char heading[1024];
  snprintf(heading, sizeof heading, "# MM-41: your %d word%s.\n%s", word_count, word_count == 1 ? "" : "s", words_help);
  int rc = -1;
  bool keep = false;
  if (words_write_file(orig, NULL) == 0 && words_write_file(path, heading) == 0) {
    int ran = edit_run("edit words", path);
    if (ran > 0) { printf("edit words: the editor reported a failure; nothing was changed\n"); rc = 0; }
    else if (ran == 0) {
      bool was_batch = batch_mode;
      batch_mode = true;                         /* no "New word" line for each of them */
      long errs = error_count;
      int read = words_read_file(path);
      if (read != 0 || error_count != errs) {
        words_read_file(orig);                   /* as they were */
        batch_mode = was_batch;
        fprintf(stderr, "  no word was changed; your text is kept in %s\n", path);
        keep = true;
        if (error_count == errs) mm_error("edit words: the file could not be read as words");
      } else {
        batch_mode = was_batch;
        printf("%d word%s defined\n", word_count, word_count == 1 ? "" : "s");
        rc = 0;
      }
    }
  }
  unlink(orig);
  free(orig);
  edit_cleanup(dir, path, keep);
  skip_stack_printing = true;
  return rc;
}

/* "name" editword (edit <name> at the prompt): one word, new or old. */
int op_editword(Stack *stack) {
  char *name;
  if (pop_string_arg(stack, "edit", &name) != 0) return -1;
  int rc = -1;
  bool keep = false;
  char *dir = NULL, *path = NULL;
  if (is_function_name(name)) { mm_error("edit: %s is a built-in command, not a word", name); goto done; }
  dir = edit_make_dir("edit");
  if (!dir) goto done;
  path = edit_path(dir, "word.txt");
  {
    FILE *f = fopen(path, "w");
    if (!f) { mm_perror(path); goto done; }
    const user_word *w = find_word(name);
    if (!w) fprintf(f, "# MM-41: a new word, %s. Write its body after the name.\n", name);
    else if (w->is_macro) fprintf(f, "# MM-41: the word %s of the module %s. Saving defines a word of your own\n# with this name, which is used in place of the module's.\n", name, w->module);
    else fprintf(f, "# MM-41: the word %s.\n", name);
    fputs(words_help, f);
    fprintf(f, "%s %s\n", name, w ? w->body : "");
    if (fclose(f) != 0) { mm_perror(path); goto done; }
  }
  int ran = edit_run("edit", path);
  if (ran > 0) { printf("edit: the editor reported a failure; nothing was changed\n"); rc = 0; goto done; }
  if (ran < 0) goto done;
  {
    FILE *f = fopen(path, "r");
    if (!f) { mm_error("edit: cannot read %s back (%s)", path, strerror(errno)); goto done; }
    char *line = NULL; size_t cap = 0;
    int defined = 0;
    rc = 0;
    while (getline(&line, &cap, f) != -1) {
      char *p = line;
      while (isspace((unsigned char)*p)) p++;
      if (!*p || *p == '#') continue;
      char *n0 = p;
      while (*p && !isspace((unsigned char)*p)) p++;
      if (*p) *p++ = '\0';
      while (isspace((unsigned char)*p)) p++;
      char *e = p + strlen(p);
      while (e > p && isspace((unsigned char)e[-1])) *--e = '\0';
      if (!*p) continue;                          /* a name with no body: nothing to define */
      if (define_word(n0, p, false) != 0) { rc = -1; break; }
      defined++;
    }
    free(line);
    fclose(f);
    if (rc != 0) { fprintf(stderr, "  your text is kept in %s\n", path); keep = true; }
    else if (!defined) printf("edit: no body in the file; nothing was defined\n");
  }
done:
  free(name);
  edit_cleanup(dir, path, keep);
  skip_stack_printing = true;
  return rc;
}
