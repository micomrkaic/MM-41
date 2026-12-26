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
#include "errors.h"
#include "labels.h"
#include <dirent.h>
#include <unistd.h>
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "eval_fun.h"
#include "globals.h"
#include "lexer.h"
#include "ops.h"
#include "words.h"

user_word *words = NULL;
int word_count = 0;
static int word_cap = 0;
user_word *macros = NULL;
int macro_count = 0;
static int macro_cap = 0;

static int word_depth = 0;     /* current nesting of running words */

static const char *control_words[] = {
  "if", "else", "then", "begin", "until", "while", "repeat",
  "do", "loop", "+loop", "i", "j", NULL
};

bool is_control_word(const char *t) {
  for (int i = 0; control_words[i]; i++)
    if (strcmp(t, control_words[i]) == 0) return true;
  return false;
}

/* ======================= lookup ======================= */

static user_word *find_in(user_word *tab, int n, const char *name) {
  for (int i = 0; i < n; i++)
    if (strcmp(tab[i].name, name) == 0) return &tab[i];
  return NULL;
}

user_word *find_word(const char *name) {
  user_word *w = find_in(words, word_count, name);
  return w ? w : find_in(macros, macro_count, name);
}

static void free_word(user_word *w) {
  free(w->body);
  free(w->code);
  w->body = NULL;
  w->code = NULL;
  w->ncode = 0;
}

/* ======================= compiler ======================= */

typedef enum { C_IF, C_ELSE, C_BEGIN, C_WHILE, C_DO } ctl_kind;
typedef struct { ctl_kind k; int pc; } ctl_entry;

static const char *ctl_name(ctl_kind k) {
  switch (k) {
  case C_IF: return "if"; case C_ELSE: return "else"; case C_BEGIN: return "begin";
  case C_WHILE: return "while"; case C_DO: return "do";
  }
  return "?";
}

/* Compile body into *out. Identifiers must be known words (or self). */
static int compile(const char *self, const char *body, WInstr **out, int *nout) {
  int cap = 32, pc = 0, nctl = 0, ndo = 0, rc = 0;
  WInstr *code = malloc((size_t)cap * sizeof *code);
  if (!code) return mm_error("Out of memory");
  ctl_entry ctl[64];
  Lexer lx = { .input = body, .pos = 0 };

#define FAIL(...) do { mm_error(__VA_ARGS__); rc = -1; goto done; } while (0)
#define EMIT(kind_, target_) do {                                           \
    if (pc >= cap) {                                                        \
      cap *= 2;                                                             \
      WInstr *n_ = realloc(code, (size_t)cap * sizeof *n_);                 \
      if (!n_) { FAIL("Out of memory"); }                                   \
      code = n_;                                                            \
    }                                                                       \
    code[pc].kind = (kind_); code[pc].target = (target_); code[pc].tok = tok; pc++; } while (0)
#define NEED(kind_, name_) do { if (nctl == 0 || ctl[nctl - 1].k != (kind_)) \
    FAIL("%s: '%s' without matching '%s'", self, name_, ctl_name(kind_)); } while (0)
#define PUSHCTL(kind_) do { if (nctl >= 64) FAIL("%s: control structures nested too deeply", self); \
    ctl[nctl].k = (kind_); ctl[nctl].pc = pc; nctl++; } while (0)

  for (;;) {
    Token tok = next_token(&lx);
    if (tok.type == TOK_EOF) break;
    if (tok.type == TOK_UNKNOWN) FAIL("%s: illegal token '%s'", self, tok.text);
    if (tok.type == TOK_COLON || tok.type == TOK_SEMICOLON)
      FAIL("%s: ':' and ';' cannot appear inside a definition", self);
    const char *t = tok.text;
    if (tok.type != TOK_IDENTIFIER && tok.type != TOK_FUNCTION) { EMIT(W_TOKEN, -1); continue; }

    if (!strcmp(t, "if")) {
      PUSHCTL(C_IF); EMIT(W_BRANCH0, -1);
    } else if (!strcmp(t, "else")) {
      NEED(C_IF, t);
      EMIT(W_BRANCH, -1);
      code[ctl[nctl - 1].pc].target = pc;
      ctl[nctl - 1].k = C_ELSE; ctl[nctl - 1].pc = pc - 1;
    } else if (!strcmp(t, "then")) {
      if (nctl == 0 || (ctl[nctl - 1].k != C_IF && ctl[nctl - 1].k != C_ELSE))
        FAIL("%s: 'then' without matching 'if'", self);
      code[ctl[--nctl].pc].target = pc;
    } else if (!strcmp(t, "begin")) {
      PUSHCTL(C_BEGIN);
    } else if (!strcmp(t, "until")) {
      NEED(C_BEGIN, t);
      EMIT(W_BRANCH0, ctl[--nctl].pc);
    } else if (!strcmp(t, "while")) {
      NEED(C_BEGIN, t);
      PUSHCTL(C_WHILE); EMIT(W_BRANCH0, -1);
    } else if (!strcmp(t, "repeat")) {
      NEED(C_WHILE, t);
      int wpc = ctl[--nctl].pc;
      int bpc = ctl[--nctl].pc;
      EMIT(W_BRANCH, bpc);
      code[wpc].target = pc;
    } else if (!strcmp(t, "do")) {
      if (ndo >= MAX_LOOP_NEST) FAIL("%s: do loops nested deeper than %d", self, MAX_LOOP_NEST);
      PUSHCTL(C_DO); EMIT(W_DO, -1); ndo++;
    } else if (!strcmp(t, "loop") || !strcmp(t, "+loop")) {
      NEED(C_DO, t);
      int dpc = ctl[--nctl].pc;
      EMIT(t[0] == '+' ? W_PLOOP : W_LOOP, dpc + 1);
      code[dpc].target = pc;
      ndo--;
    } else if (!strcmp(t, "i")) {
      if (ndo < 1) FAIL("%s: 'i' outside a do loop", self);
      EMIT(W_I, -1);
    } else if (!strcmp(t, "j")) {
      if (ndo < 2) FAIL("%s: 'j' needs two nested do loops", self);
      EMIT(W_J, -1);
    } else if (tok.type == TOK_FUNCTION) {
      EMIT(W_TOKEN, -1);
    } else {
      if (strcmp(t, self) != 0 && !find_word(t))
        FAIL("%s: undefined word '%s'", self, t);
      EMIT(W_TOKEN, -1);
    }
  }
  if (nctl > 0) FAIL("%s: unterminated '%s'", self, ctl_name(ctl[nctl - 1].k));
done:
  if (rc != 0) { free(code); return -1; }
  *out = code; *nout = pc;
  return 0;
#undef FAIL
#undef EMIT
#undef NEED
#undef PUSHCTL
}

/* ======================= definition ======================= */

static int validate_name(const char *name) {
  size_t l = strlen(name);
  if (l == 0) return mm_error("Missing word name");
  if (l >= MAX_WORD_NAME) return mm_error("Word name '%s' longer than %d characters", name, MAX_WORD_NAME - 1);
  for (const char *p = name; *p; p++)
    if (!isalnum((unsigned char)*p) && *p != '_')
      return mm_error("Word name '%s' may only contain letters, digits and '_'", name);
  if (isdigit((unsigned char)name[0])) return mm_error("Word name '%s' cannot start with a digit", name);
  if (find_op(name) >= 0) return mm_error("'%s' is a built-in command", name);
  if (is_control_word(name)) return mm_error("'%s' is a control word", name);
  return 0;
}

/* A body as it is kept: each line trimmed and its runs of blanks reduced to
   one (not inside a string), empty lines dropped, the lines joined by '\n'.
   A one-line body is what it always was; a body written over several lines
   keeps its lines, and the comments on them, for listwords, usage,
   savewords and edit. */
static char *normalise(const char *body) {
  size_t n = strlen(body);
  char *out = malloc(n + 1);
  if (!out) return NULL;
  size_t o = 0, line_start = 0;
  bool sp = true, in_str = false, in_comment = false;
  for (size_t i = 0; i < n; i++) {
    char c = body[i];
    if (c == '\n' || c == '\r') {
      while (o > line_start && out[o - 1] == ' ') o--;
      if (o > line_start) { out[o++] = '\n'; line_start = o; }
      sp = true; in_str = false; in_comment = false;
      continue;
    }
    if (in_str) {
      out[o++] = c;
      if (c == '\\' && body[i + 1] && body[i + 1] != '\n') out[o++] = body[++i];
      else if (c == '"') in_str = false;
      continue;
    }
    if (isspace((unsigned char)c)) { if (!sp) { out[o++] = ' '; sp = true; } continue; }
    if (!in_comment) {
      if (c == '"') in_str = true;
      else if (c == '\\' || c == '#') in_comment = true;
    }
    out[o++] = c; sp = false;
  }
  while (o > 0 && (out[o - 1] == ' ' || out[o - 1] == '\n')) o--;
  out[o] = '\0';
  return out;
}

/* The comment on a line of a body, NULL if it has none. */
static const char *comment_on(const char *line, const char *end) {
  bool in_str = false;
  for (const char *p = line; p < end; p++) {
    if (in_str) { if (*p == '\\' && p + 1 < end) p++; else if (*p == '"') in_str = false; }
    else if (*p == '"') in_str = true;
    else if (*p == '\\' || *p == '#') return p;
  }
  return NULL;
}

/* A definition as it is typed: ": name body ;", a body of several lines
   with the later ones indented under `lead`, and the ; on a line of its own
   when the last line ends in a comment (which would swallow it). */
void word_print(FILE *out, const user_word *w, const char *lead, const char *after) {
  fprintf(out, "%s: %s ", lead, w->name);
  const char *p = w->body, *last = p;
  for (;;) {
    const char *e = strchr(p, '\n');
    size_t len = e ? (size_t)(e - p) : strlen(p);
    fprintf(out, "%.*s", (int)len, p);
    last = p;
    if (!e) break;
    fprintf(out, "\n%s    ", lead);
    p = e + 1;
  }
  if (comment_on(last, last + strlen(last))) fprintf(out, "\n%s;", lead);
  else fprintf(out, "%s;", w->body[0] ? " " : "");
  fprintf(out, "%s\n", after ? after : "");
}

/* A word as a words file holds it: name and first line, the further lines
   indented. */
static void write_entry(FILE *f, const user_word *w) {
  fprintf(f, "%s ", w->name);
  for (const char *p = w->body; ; ) {
    const char *e = strchr(p, '\n');
    if (!e) { fprintf(f, "%s\n", p); break; }
    fprintf(f, "%.*s\n    ", (int)(e - p), p);
    p = e + 1;
  }
}

static int grow(user_word **tab, int *cap, int count) {
  if (count < *cap) return 0;
  int nc = *cap ? 2 * *cap : 32;
  user_word *n = realloc(*tab, (size_t)nc * sizeof *n);
  if (!n) return mm_error("Out of memory");
  *tab = n; *cap = nc;
  return 0;
}

int define_word(const char *name, const char *body, bool is_macro) {
  if (word_depth > 0) return mm_error("Cannot define a word while a word is running");
  if (validate_name(name) != 0) return -1;
  WInstr *code; int ncode;
  if (compile(name, body, &code, &ncode) != 0) return -1;
  char *norm = normalise(body);
  if (!norm) { free(code); return mm_error("Out of memory"); }

  user_word **tab = is_macro ? &macros : &words;
  int *count = is_macro ? &macro_count : &word_count;
  int *cap = is_macro ? &macro_cap : &word_cap;
  user_word *w = find_in(*tab, *count, name);
  if (w) {
    free_word(w);
  } else {
    if (grow(tab, cap, *count) != 0) { free(code); free(norm); return -1; }
    w = &(*tab)[(*count)++];
    memset(w, 0, sizeof *w);
    snprintf(w->name, sizeof w->name, "%s", name);
  }
  w->body = norm; w->code = code; w->ncode = ncode; w->is_macro = is_macro;
  w->module[0] = '\0';
  if (!is_macro && (!batch_mode || verbose_mode)) {
    int lines = 1;
    for (const char *q = w->body; *q; q++) lines += *q == '\n';
    if (lines == 1) printf("New word %s <- %s\n", w->name, w->body);
    else printf("New word %s (%d lines; \"%s\" usage shows it)\n", w->name, lines, w->name);
  }
  return 0;
}

/* The first ; of a definition that is not in a string, a matrix or a
   comment: the one that ends it. NULL if there is none yet. */
static const char *closing_semicolon(const char *s) {
  int depth = 0;
  bool in_str = false;
  for (const char *p = s; *p; p++) {
    if (in_str) {                                        /* a string ends with its line at the latest */
      if (*p == '\\' && p[1] && p[1] != '\n') p++;
      else if (*p == '"' || *p == '\n') in_str = false;
      continue;
    }
    switch (*p) {
    case '"': in_str = true; break;
    case '[': depth++; break;
    case ']': if (depth > 0) depth--; break;
    case '\\': case '#':
      while (p[1] && p[1] != '\n') p++;
      break;
    case ';': if (depth == 0) return p; break;
    default: break;
    }
  }
  return NULL;
}

/* A definition that has been begun and not yet closed: its text so far. */
static char *open_def;

bool definition_open(void) { return open_def != NULL; }

static void open_name(char *out, size_t n) {
  const char *p = open_def ? open_def : "";
  while (isspace((unsigned char)*p) || *p == ':') p++;
  size_t k = 0;
  while (p[k] && !isspace((unsigned char)p[k]) && k + 1 < n) { out[k] = p[k]; k++; }
  out[k] = '\0';
}

/* The input has ended (a file, a string given to eval, the script) with a
   definition still open: say so and forget it. */
void definition_end_of_input(const char *where) {
  if (!open_def) return;
  char name[MAX_WORD_NAME + 8];
  open_name(name, sizeof name);
  free(open_def); open_def = NULL;
  mm_error("%s: the definition of '%s' has no closing ';'", where, name[0] ? name : "?");
}

/* ": name body ;", on one line or over several: a line that begins a
   definition and does not close it keeps the lines that follow until the
   one with the ; -- an empty line gives the definition up. Returns 0 if
   the line is not part of a definition, 1 if it completed one, 2 if it was
   taken into one that is still open, -1 on an error. */
int is_word_definition(const char *s) {
  if (!open_def) {
    const char *p = s;
    while (isspace((unsigned char)*p)) p++;
    if (*p != ':') return 0;
  } else {
    const char *p = s;
    while (isspace((unsigned char)*p)) p++;
    if (!*p) {
      char name[MAX_WORD_NAME + 8];
      open_name(name, sizeof name);
      free(open_def); open_def = NULL;
      if (batch_mode) return mm_error("the definition of '%s' has no closing ';' (an empty line ends an unfinished definition)", name[0] ? name : "?");
      printf("the definition of %s is given up (no ;)\n", name[0] ? name : "the word");
      return -1;
    }
  }
  /* the text so far, with this line */
  size_t have = open_def ? strlen(open_def) : 0, add = strlen(s);
  char *text = xrealloc(open_def, have + add + 2);
  if (have) text[have++] = '\n';
  memcpy(text + have, s, add + 1);
  open_def = text;

  const char *semi = closing_semicolon(text);
  if (!semi) {                                           /* more lines to come */
    if (have) return 2;
    /* the first line: the name has to be there and has to be a good one,
       so a wrong one is told now and not five lines on */
    char first[MAX_WORD_NAME + 32];
    open_name(first, sizeof first);
    if (first[0] && validate_name(first) == 0) return 2;
    if (!first[0]) mm_error("Missing word name after ':'");
    free(open_def); open_def = NULL;
    return -1;
  }

  open_def = NULL;                                       /* closed, one way or the other */
  int rc = -1;
  const char *p = text;
  while (isspace((unsigned char)*p)) p++;
  p++;                                                   /* the colon */
  while (isspace((unsigned char)*p)) p++;
  const char *ns = p;
  while (p < semi && !isspace((unsigned char)*p)) p++;
  char name[MAX_WORD_NAME + 32];
  size_t nl = (size_t)(p - ns);
  if (nl >= sizeof name) nl = sizeof name - 1;
  memcpy(name, ns, nl); name[nl] = '\0';

  const char *after = semi + 1;
  while (isspace((unsigned char)*after)) after++;
  if (nl == 0) mm_error("Missing word name after ':'");
  else if (*after && *after != '\\' && *after != '#')
    mm_error("Definition of '%s' must end with ';' (nothing but a comment may follow it on the line)", name);
  else {
    char *body = xstrndup(p, (size_t)(semi - p));
    rc = define_word(name, body, false) == 0 ? 1 : -1;
    free(body);
  }
  free(text);
  return rc;
}

/* ======================= execution ======================= */

int exec_word(Stack *stack, user_word *w) {
  if (word_depth >= MAX_WORD_DEPTH)
    return mm_error("Runaway recursion: word nesting deeper than %d (in '%s')", MAX_WORD_DEPTH, w->name);
  struct { double index, limit; } lp[MAX_LOOP_NEST];
  int nl = 0;
  long errors_before = error_count;
  /* a word is run by a token, which has a recovery point for running out of
     memory; each of the word's own tokens sets its own, and nothing in this
     loop may jump past the bookkeeping below */
  jmp_buf *outer = mm_nomem_escape;
  mm_nomem_escape = NULL;
  word_depth++;
  for (int pc = 0; pc < w->ncode && error_count == errors_before; ) {
    WInstr *in = &w->code[pc];
    switch (in->kind) {
    case W_TOKEN:
      evaluate_one_token(stack, &in->tok);
      pc++;
      break;
    case W_BRANCH:
      pc = in->target;
      break;
    case W_BRANCH0: {
      labels_clear();                              /* it takes the flag: what was named has moved */
      stack_coerce_real(stack, 0);
      if (stack->top < 0 || stack->items[stack->top].type != TYPE_REAL) {
        mm_error("%s: conditional needs a real flag on the stack", w->name);
        break;
      }
      double f = pop(stack).real;
      pc = (f == 0.0) ? in->target : pc + 1;
      break;
    }
    case W_DO: {
      labels_clear();
      stack_coerce_real(stack, 0); stack_coerce_real(stack, 1);
      if (stack->top < 1 || stack->items[stack->top].type != TYPE_REAL ||
          stack->items[stack->top - 1].type != TYPE_REAL) {
        mm_error("%s: do needs real limit and start", w->name);
        break;
      }
      double start = pop(stack).real, limit = pop(stack).real;
      if (start == limit) { pc = in->target; break; }
      lp[nl].index = start; lp[nl].limit = limit; nl++;
      pc++;
      break;
    }
    case W_LOOP:
      lp[nl - 1].index += 1.0;
      if (lp[nl - 1].index < lp[nl - 1].limit) pc = in->target; else { nl--; pc++; }
      break;
    case W_PLOOP: {
      labels_clear();
      stack_coerce_real(stack, 0);
      if (stack->top < 0 || stack->items[stack->top].type != TYPE_REAL) {
        mm_error("%s: +loop needs a real increment", w->name);
        break;
      }
      double inc = pop(stack).real;
      lp[nl - 1].index += inc;
      bool again = inc >= 0 ? lp[nl - 1].index < lp[nl - 1].limit : lp[nl - 1].index >= lp[nl - 1].limit;
      if (again) pc = in->target; else { nl--; pc++; }
      break;
    }
    case W_I: labels_clear(); push_real(stack, lp[nl - 1].index); pc++; break;
    case W_J: labels_clear(); push_real(stack, lp[nl - 2].index); pc++; break;
    }
  }
  word_depth--;
  mm_nomem_escape = outer;
  if (error_count != errors_before && word_depth == 0) {
    fflush(stdout);
    fprintf(stderr, "  (in word '%s')\n", w->name);
  }
  return error_count == errors_before ? 0 : -1;
}

/* ======================= listing / deleting ======================= */

/* A body in a listing: its further lines under the first, `col` columns in. */
static void print_body(const char *body, int col) {
  for (const char *p = body; ; ) {
    const char *e = strchr(p, '\n');
    if (!e) { printf("%s\n", p); break; }
    printf("%.*s\n%*s", (int)(e - p), p, col, "");
    p = e + 1;
  }
}

static void list_table(user_word *tab, int n, const char *what) {
  if (n == 0) { printf("  (no %s defined)\n", what); return; }
  for (int i = 0; i < n; i++) {
    printf("%2d. %16s: ", i, tab[i].name);
    print_body(tab[i].body, 22);
  }
}

void list_words(void)  { list_table(words, word_count, "words"); }

void list_macros(void) {
  if (macro_count == 0) { printf("  (no word modules loaded)\n"); return; }
  for (int m = 0; m < word_module_count; m++) {
    printf("[%s %s]\n", word_modules[m].name, word_modules[m].version);
    for (int i = 0; i < macro_count; i++)
      if (strcmp(macros[i].module, word_modules[m].name) == 0)
        { printf("  %16s: ", macros[i].name); print_body(macros[i].body, 20); }
  }
}

void delete_word(Stack *stack) {
  if (word_depth > 0) { mm_error("delword cannot run inside a word"); return; }
  stack_element a = pop(stack);
  int index = -1;
  if (a.type == TYPE_STRING) {            /* by name, as the listing spells it */
    for (int i = 0; i < word_count; i++)
      if (strcmp(words[i].name, a.string) == 0) { index = i; break; }
    if (index < 0) {
      mm_error("delword: no word of yours is named '%s' (listwords shows them)", a.string);
      stack_element_free(&a);
      return;
    }
    stack_element_free(&a);
  } else if (a.type != TYPE_REAL || !whole_in(a.real, 0, 1e9)) {
    stack_element_free(&a);
    mm_error("delword: needs the word's name in quotes, or its number from listwords");
    return;
  } else {
    index = (int)a.real;
    if (index < 0 || index >= word_count) { mm_error("delword: no word number %d", index); return; }
  }
  printf("Deleted %s\n", words[index].name);
  free_word(&words[index]);
  memmove(&words[index], &words[index + 1], (size_t)(word_count - index - 1) * sizeof *words);
  word_count--;
}

void clear_words(void) {
  if (word_depth > 0) { mm_error("clrwords cannot run inside a word"); return; }
  for (int i = 0; i < word_count; i++) free_word(&words[i]);
  word_count = 0;
}

void free_words(void) {
  clear_words();
  for (int i = 0; i < macro_count; i++) free_word(&macros[i]);
  free(words); free(macros);
  words = macros = NULL;
  word_count = macro_count = word_cap = macro_cap = 0;
}

/* ======================= files ======================= */

int save_words_to_file(void) {
  const char *path = WORDS_PATH;
  FILE *f = fopen(path, "w");
  if (!f) return mm_perror(path);
  fprintf(f, "# MM-41 user words: name followed by the body\n");
  fprintf(f, "# (the further lines of a longer word are indented)\n");
  for (int i = 0; i < word_count; i++) write_entry(f, &words[i]);
  if (fclose(f) != 0) return mm_perror(path);
  printf("%d word%s saved\n", word_count, word_count == 1 ? "" : "s");
  return 0;
}

/* A words file (user_words.txt, a word module, what edit writes) holds one
   word after another: its name and body on a line, the body's further
   lines indented under it; or the definition as it is typed, ": name body ;",
   which runs to its ; however many lines that takes. Empty lines are
   skipped; a line beginning with # or \ at the margin is a comment. */
typedef struct { FILE *f; char *line; size_t cap; char *held; int lineno, held_no; } WordReader;

/* The next line, without its line end; NULL at the end of the file. */
static char *reader_line(WordReader *r, int *no) {
  if (r->held) {
    free(r->line);
    r->line = r->held; r->held = NULL; r->cap = strlen(r->line) + 1;
    *no = r->held_no;
    return r->line;
  }
  ssize_t n = getline(&r->line, &r->cap, r->f);
  if (n < 0) return NULL;
  while (n > 0 && (r->line[n - 1] == '\n' || r->line[n - 1] == '\r')) r->line[--n] = '\0';
  *no = ++r->lineno;
  return r->line;
}

static void reader_close(WordReader *r) { free(r->line); free(r->held); if (r->f) fclose(r->f); }

static void append_body_line(char **body, const char *text) {
  size_t have = strlen(*body), add = strlen(text);
  *body = xrealloc(*body, have + add + 2);
  (*body)[have] = '\n';
  memcpy(*body + have + 1, text, add + 1);
}

/* 1: an entry (name and body are the caller's to free, *line where it began);
   2: a comment line at the margin, in *comment (the caller's to free), when
      the caller asks for them;
   0: the end of the file; -1: an entry that makes no sense, reported. */
static int next_entry(WordReader *r, const char *path, char **name, char **body, int *line, char **comment) {
  for (;;) {
    int no;
    char *raw = reader_line(r, &no);
    if (!raw) return 0;
    char *p = raw;
    while (isspace((unsigned char)*p)) p++;
    char *e = p + strlen(p);
    while (e > p && isspace((unsigned char)e[-1])) e--;
    *e = '\0';
    if (!*p) continue;
    if (*p == '#' || *p == '\\') {
      if (comment) { *comment = xstrdup(p); return 2; }
      continue;
    }
    *line = no;
    if (*p == ':') {                                   /* : name body ;  to its ; */
      char *text = xstrdup(p);
      const char *semi;
      while (!(semi = closing_semicolon(text))) {
        int no2;
        char *more = reader_line(r, &no2);
        if (!more) {
          mm_error("%s, line %d: definition does not end with ';'", path, no);
          free(text);
          return -1;
        }
        append_body_line(&text, more);
      }
      const char *q = text + 1;
      while (isspace((unsigned char)*q)) q++;
      const char *ns = q;
      while (q < semi && !isspace((unsigned char)*q)) q++;
      const char *after = semi + 1;
      while (isspace((unsigned char)*after)) after++;
      if (*after && *after != '\\' && *after != '#') {
        mm_error("%s, line %d: nothing but a comment may follow the ';' of a definition", path, no);
        free(text);
        return -1;
      }
      *name = xstrndup(ns, (size_t)(q - ns));
      *body = xstrndup(q, (size_t)(semi - q));
      free(text);
      return 1;
    }
    char *ns = p;                                      /* name body, further lines indented */
    while (*p && !isspace((unsigned char)*p)) p++;
    *name = xstrndup(ns, (size_t)(p - ns));
    while (isspace((unsigned char)*p)) p++;
    *body = xstrdup(p);
    for (;;) {
      int no2;
      char *more = reader_line(r, &no2);
      if (!more) break;
      char *m = more;
      while (isspace((unsigned char)*m)) m++;
      if (!*m) continue;                               /* an empty line */
      if (more[0] != ' ' && more[0] != '\t') {         /* at the margin: the next word, or a comment */
        r->held = xstrdup(more); r->held_no = no2;
        break;
      }
      char *me = m + strlen(m);
      while (me > m && isspace((unsigned char)me[-1])) me--;
      *me = '\0';
      append_body_line(body, m);
    }
    return 1;
  }
}

/* Two passes so a body may refer to a word defined later in the file:
   register every name with an empty body, then compile each body. Entries
   that fail to compile are dropped with their line number. */
static int load_table(const char *path, bool is_macro, bool quiet_if_missing) {
  if (word_depth > 0) return mm_error("Cannot load words while a word is running");
  FILE *f = fopen(path, "r");
  if (!f) {
    if (quiet_if_missing && errno == ENOENT) return 0;
    return mm_perror(path);
  }
  user_word **tab = is_macro ? &macros : &words;
  int *count = is_macro ? &macro_count : &word_count;
  int *cap = is_macro ? &macro_cap : &word_cap;
  for (int i = 0; i < *count; i++) free_word(&(*tab)[i]);
  *count = 0;

  struct { char *name, *body; int line; } *ent = NULL;
  int nent = 0, ecap = 0, lineno = 0, rc = 0, got;
  WordReader rd = { .f = f };
  char *name, *body;
  while ((got = next_entry(&rd, path, &name, &body, &lineno, NULL)) != 0) {
    if (got < 0) { rc = -1; continue; }
    if (validate_name(name) != 0) {
      fprintf(stderr, "  (%s, line %d)\n", path, lineno);
      free(name); free(body); rc = -1; continue;
    }
    if (nent == ecap) {
      ecap = ecap ? 2 * ecap : 32;
      void *nn = realloc(ent, (size_t)ecap * sizeof *ent);
      if (!nn) { free(name); free(body); rc = mm_error("Out of memory"); break; }
      ent = nn;
    }
    ent[nent].name = name; ent[nent].body = body; ent[nent].line = lineno; nent++;
    /* pass 1: register the name with an empty body so references resolve */
    if (grow(tab, cap, *count) == 0) {
      user_word *w = find_in(*tab, *count, name);
      if (!w) {
        w = &(*tab)[(*count)++];
        memset(w, 0, sizeof *w);
        snprintf(w->name, sizeof w->name, "%s", name);
        w->body = xstrdup("");
        w->is_macro = is_macro;
      }
    }
  }
  rd.f = NULL;
  reader_close(&rd);
  fclose(f);

  /* pass 2: compile; drop what fails */
  for (int k = 0; k < nent; k++) {
    user_word *w = find_in(*tab, *count, ent[k].name);
    WInstr *code; int ncode;
    if (w && compile(ent[k].name, ent[k].body, &code, &ncode) == 0) {
      free(w->body); free(w->code);
      w->body = normalise(ent[k].body); w->code = code; w->ncode = ncode;
    } else if (w) {
      fprintf(stderr, "  (%s, line %d)\n", path, ent[k].line);
      rc = -1;
      int idx = (int)(w - *tab);
      free_word(w);
      memmove(&(*tab)[idx], &(*tab)[idx + 1], (size_t)(*count - idx - 1) * sizeof **tab);
      (*count)--;
    }
    free(ent[k].name); free(ent[k].body);
  }
  free(ent);
  return rc;
}

int load_words_from_file(void)  { return load_table(WORDS_PATH, false, false); }

/* For edit words: the user words to a file of your choosing, with a heading
   of comment lines, and back. words_read_file replaces the user words and
   returns 0 only if every line was a word that compiled. */
int words_write_file(const char *path, const char *heading) {
  FILE *f = fopen(path, "w");
  if (!f) return mm_perror(path);
  if (heading) fputs(heading, f);
  for (int i = 0; i < word_count; i++) write_entry(f, &words[i]);
  if (fclose(f) != 0) return mm_perror(path);
  return 0;
}
int words_read_file(const char *path) { return load_table(path, false, false); }

/* Define the words in a file beside the ones there are (edit <name>): 0 if
   every one compiled; *defined counts them. A name with no body is passed
   over. */
int words_define_file(const char *path, int *defined) {
  FILE *f = fopen(path, "r");
  if (!f) return mm_perror(path);
  WordReader rd = { .f = f };
  char *name, *body;
  int line, got, rc = 0;
  *defined = 0;
  while ((got = next_entry(&rd, path, &name, &body, &line, NULL)) != 0) {
    if (got < 0) { rc = -1; continue; }
    const char *b = body;
    while (isspace((unsigned char)*b)) b++;
    if (*b) { if (define_word(name, body, false) == 0) (*defined)++; else rc = -1; }
    free(name); free(body);
  }
  reader_close(&rd);
  return rc;
}
int autoload_words(void)        { return load_table(WORDS_PATH, false, true); }

/* ======================= word modules ======================= */

WordModule word_modules[MAX_WORD_MODULES];
int        word_module_count = 0;

static WordModule *find_word_module(const char *name) {
  for (int i = 0; i < word_module_count; i++)
    if (strcmp(word_modules[i].name, name) == 0) return &word_modules[i];
  return NULL;
}

static void remove_macros_of(const char *module) {
  int k = 0;
  for (int i = 0; i < macro_count; i++) {
    if (strcmp(macros[i].module, module) == 0) free_word(&macros[i]);
    else macros[k++] = macros[i];
  }
  macro_count = k;
}

/* The module name is the file's base name without .mm; a header line
   "\ module NAME VERSION SUMMARY..." may override the name and add the rest. */
static void module_name_from_path(const char *path, char *out, size_t n) {
  const char *b = strrchr(path, '/');
  b = b ? b + 1 : path;
  snprintf(out, n, "%s", b);
  size_t l = strlen(out);
  if (l > 3 && strcmp(out + l - 3, ".mm") == 0) out[l - 3] = '\0';
}

static int load_word_module(const char *path, const char *fallback_name) {
  if (word_depth > 0) return mm_error("Cannot load a module while a word is running");
  FILE *f = fopen(path, "r");
  if (!f) return mm_perror(path);

  WordModule wm;
  memset(&wm, 0, sizeof wm);
  if (fallback_name) snprintf(wm.name, sizeof wm.name, "%s", fallback_name);
  else module_name_from_path(path, wm.name, sizeof wm.name);
  snprintf(wm.version, sizeof wm.version, "1.0");

  struct { char *name, *body; int line; } *ent = NULL;
  int nent = 0, ecap = 0, lineno = 0, rc = 0, got;
  WordReader rd = { .f = f };
  char *name, *body, *note;
  while ((got = next_entry(&rd, path, &name, &body, &lineno, &note)) != 0) {
    if (got < 0) { rc = -1; continue; }
    if (got == 2) {
      /* header: \ module name version summary */
      char *q = note + 1;
      while (isspace((unsigned char)*q)) q++;
      if (strncmp(q, "module", 6) == 0 && isspace((unsigned char)q[6])) {
        char mname[MAX_WORD_NAME] = "", ver[16] = "";
        int used = 0;
        if (sscanf(q + 6, "%31s %15s%n", mname, ver, &used) >= 1) {
          snprintf(wm.name, sizeof wm.name, "%s", mname);
          if (ver[0]) snprintf(wm.version, sizeof wm.version, "%s", ver);
          char *sm = q + 6 + used;
          while (*sm && isspace((unsigned char)*sm)) sm++;
          free(wm.summary);
          wm.summary = *sm ? xstrdup(sm) : NULL;
        }
      }
      free(note);
      continue;
    }
    if (validate_name(name) != 0) {
      fprintf(stderr, "  (%s, line %d)\n", path, lineno);
      free(name); free(body); rc = -1; continue;
    }
    user_word *other = find_in(macros, macro_count, name);
    if (other && strcmp(other->module, wm.name) != 0) {
      mm_error("%s, line %d: '%s' is already defined by module %s", path, lineno, name, other->module);
      free(name); free(body); rc = -1; continue;
    }
    if (nent == ecap) {
      ecap = ecap ? 2 * ecap : 32;
      void *nn = realloc(ent, (size_t)ecap * sizeof *ent);
      if (!nn) { free(name); free(body); rc = mm_error("Out of memory"); break; }
      ent = nn;
    }
    ent[nent].name = name; ent[nent].body = body; ent[nent].line = lineno; nent++;
  }
  rd.f = NULL;
  reader_close(&rd);
  fclose(f);

  /* (re)loading replaces the module's previous words */
  WordModule *slot = find_word_module(wm.name);
  if (slot) {
    remove_macros_of(wm.name);
    free(slot->summary); free(slot->path);
  } else {
    if (word_module_count >= MAX_WORD_MODULES) {
      for (int k = 0; k < nent; k++) { free(ent[k].name); free(ent[k].body); }
      free(ent); free(wm.summary);
      return mm_error("too many word modules (max %d)", MAX_WORD_MODULES);
    }
    slot = &word_modules[word_module_count++];
  }
  *slot = wm;
  slot->path = xstrdup(path);
  slot->nwords = 0;

  /* pass 1: names, so forward references resolve */
  for (int k = 0; k < nent; k++) {
    if (grow(&macros, &macro_cap, macro_count) != 0) continue;
    if (!find_in(macros, macro_count, ent[k].name)) {
      user_word *w = &macros[macro_count++];
      memset(w, 0, sizeof *w);
      snprintf(w->name, sizeof w->name, "%s", ent[k].name);
      snprintf(w->module, sizeof w->module, "%s", wm.name);
      w->body = xstrdup("");
      w->is_macro = true;
    }
  }
  /* pass 2: compile; drop what fails */
  for (int k = 0; k < nent; k++) {
    user_word *w = find_in(macros, macro_count, ent[k].name);
    WInstr *code; int ncode;
    if (w && compile(ent[k].name, ent[k].body, &code, &ncode) == 0) {
      free(w->body); free(w->code);
      w->body = normalise(ent[k].body); w->code = code; w->ncode = ncode;
      slot->nwords++;
    } else if (w) {
      fprintf(stderr, "  (%s, line %d)\n", path, ent[k].line);
      rc = -1;
      int idx = (int)(w - macros);
      free_word(w);
      memmove(&macros[idx], &macros[idx + 1], (size_t)(macro_count - idx - 1) * sizeof *macros);
      macro_count--;
    }
    free(ent[k].name); free(ent[k].body);
  }
  free(ent);
  return rc;
}

int use_word_module(const char *name_or_path) {
  if (strchr(name_or_path, '/') || access(name_or_path, R_OK) == 0)
    return load_word_module(name_or_path, NULL);
  char rel[MAX_WORD_NAME + 16];
  snprintf(rel, sizeof rel, "modules/%.31s.mm", name_or_path);
  const char *p = app_path(rel);
  if (access(p, R_OK) != 0)
    return mm_error("use: no word module '%s' (not a file, and no modules/%s.mm in the config directory)", name_or_path, name_or_path);
  return load_word_module(p, name_or_path);
}

int unuse_word_module(const char *name) {
  if (word_depth > 0) return mm_error("Cannot unload a module while a word is running");
  WordModule *m = find_word_module(name);
  if (!m) return mm_error("unuse: no word module '%s' is loaded", name);
  remove_macros_of(name);
  free(m->summary); free(m->path);
  int idx = (int)(m - word_modules);
  memmove(&word_modules[idx], &word_modules[idx + 1], (size_t)(word_module_count - idx - 1) * sizeof *word_modules);
  word_module_count--;
  return 0;
}

static int cmp_str(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

/* Load every *.mm in the config directory's modules/ folder, in name order. */
int autoload_word_modules(void) {
  const char *dir = app_path("modules");
  DIR *d = opendir(dir);
  if (!d) return 0;                                   /* no slots: nothing plugged in */
  char *names[MAX_WORD_MODULES]; int n = 0;
  struct dirent *e;
  while ((e = readdir(d)) != NULL && n < MAX_WORD_MODULES) {
    size_t l = strlen(e->d_name);
    if (l > 3 && strcmp(e->d_name + l - 3, ".mm") == 0) names[n++] = xstrdup(e->d_name);
  }
  closedir(d);
  qsort(names, (size_t)n, sizeof names[0], cmp_str);
  int rc = 0;
  for (int i = 0; i < n; i++) {
    char rel[512];
    snprintf(rel, sizeof rel, "modules/%s", names[i]);
    if (load_word_module(app_path(rel), NULL) != 0) rc = -1;
    free(names[i]);
  }
  return rc;
}

void list_word_modules(void) {
  for (int i = 0; i < word_module_count; i++)
    printf("%-12s %-8s %5d  %s\n", word_modules[i].name, word_modules[i].version,
           word_modules[i].nwords, word_modules[i].summary ? word_modules[i].summary : "(word module)");
}
