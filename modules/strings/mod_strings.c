/*
 * This file is part of MM-41
 *
 * MM-41 is free software: you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option) any later
 * version. See <https://www.gnu.org/licenses/>.
 */

#define _POSIX_C_SOURCE 200809L        /* fileno, in print_fun.h */

#include "module.h"
#include "errors.h"
#include "stack.h"
#include "string_fun.h"
#include "print_fun.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TRY(e) do { if ((e) != 0) return -1; } while (0)


static int op_scon(Stack *stack) { (void)stack; (void)(concatenate(stack)); return 0; }
static int op_substr(Stack *stack) { (void)stack; (void)(my_substring(stack)); return 0; }
static int op_s2l(Stack *stack) { (void)stack; (void)(to_lower(stack)); return 0; }
static int op_s2u(Stack *stack) { (void)stack; (void)(to_upper(stack)); return 0; }
static int op_slen(Stack *stack) { (void)stack; (void)(string_length(stack)); return 0; }
static int op_srev(Stack *stack) { (void)stack; (void)(string_reverse(stack)); return 0; }
static int op_int2str(Stack *stack) { (void)stack; (void)(top_to_string(stack)); return 0; }

/* ---- the string functions of the HP-41's Extended Functions module:
   POSA (spos), XTOA and ATOX (chr, asc), ANUM (str2num), and the number as
   text that ARCL put into the alpha register (num2str, fix2str). Positions
   and lengths count bytes, as slen and substr do; chr and asc speak in
   Unicode code points, written and read as UTF-8. ---- */

/* s sub -- n: where sub first occurs in s, from 0; -1 if it does not */
static int op_spos(Stack *s) {
  char *sub, *str;
  TRY(pop_string_arg(s, "spos", &sub));
  if (pop_string_arg(s, "spos", &str) != 0) { free(sub); return -1; }
  const char *hit = strstr(str, sub);
  push_real(s, hit ? (double)(hit - str) : -1.0);
  free(sub); free(str);
  return 0;
}

/* n -- s */
static int op_chr(Stack *s) {
  double x;
  TRY(pop_real_arg(s, "chr", &x));
  if (!whole_in(x, 1.0, 1114111.0) || (x >= 55296.0 && x <= 57343.0))
    return mm_error("chr: needs a character code: a whole number from 1 to 1114111, the surrogates 55296 to 57343 excepted");
  unsigned long c = (unsigned long)x;
  char b[5] = { 0 };
  if (c < 0x80) b[0] = (char)c;
  else if (c < 0x800) { b[0] = (char)(0xC0 | (c >> 6)); b[1] = (char)(0x80 | (c & 0x3F)); }
  else if (c < 0x10000) { b[0] = (char)(0xE0 | (c >> 12)); b[1] = (char)(0x80 | ((c >> 6) & 0x3F)); b[2] = (char)(0x80 | (c & 0x3F)); }
  else { b[0] = (char)(0xF0 | (c >> 18)); b[1] = (char)(0x80 | ((c >> 12) & 0x3F)); b[2] = (char)(0x80 | ((c >> 6) & 0x3F)); b[3] = (char)(0x80 | (c & 0x3F)); }
  push_string(s, b);
  return 0;
}

/* s -- n: the code of the first character; a byte that begins no valid
   UTF-8 sequence counts as itself */
static int op_asc(Stack *s) {
  char *str;
  TRY(pop_string_arg(s, "asc", &str));
  const unsigned char *u = (const unsigned char *)str;
  if (!u[0]) { free(str); return mm_error("asc: the string is empty"); }
  unsigned long c = u[0];
  int more = c >= 0xF0 && c < 0xF8 ? 3 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xC0 && c < 0xE0 ? 1 : 0;
  if (more) {
    unsigned long v = c & (0xFFul >> (more + 2));
    int ok = 1;
    for (int i = 1; i <= more; i++) {
      if ((u[i] & 0xC0) != 0x80) { ok = 0; break; }
      v = (v << 6) | (u[i] & 0x3F);
    }
    if (ok) c = v;
  }
  free(str);
  push_real(s, (double)c);
  return 0;
}

/* x -- s: the number as the stack shows it */
static int op_num2str(Stack *s) {
  char buf[DECNUMDIGITS + 400];
  if (stack_top_type(s) == TYPE_DECIMAL) dec_to_string(&s->items[s->top].dec, buf, sizeof buf);
  else if (stack_top_type(s) == TYPE_REAL) format_real_display(s->items[s->top].real, buf, sizeof buf);
  else return mm_error("num2str: needs a real or a decimal number");
  stack_element e = pop(s);
  stack_element_free(&e);
  push_string(s, buf);
  return 0;
}

/* x n -- s: with n digits after the point */
static int op_fix2str(Stack *s) {
  long places;
  TRY(pop_long_arg(s, "fix2str", 0, 30, &places));
  char buf[DECNUMDIGITS + 400];
  if (stack_top_type(s) == TYPE_DECIMAL) dec_to_fixed(&s->items[s->top].dec, (int)places, buf, sizeof buf);
  else if (stack_top_type(s) == TYPE_REAL) {
    double x = s->items[s->top].real;
    if (!isfinite(x)) return mm_error("fix2str: needs a finite number");
    snprintf(buf, sizeof buf, "%.*f", (int)places, x + 0.0);
    /* a negative number that rounds to zero is written without its sign */
    if (buf[0] == '-' && strspn(buf + 1, "0.") == strlen(buf + 1)) memmove(buf, buf + 1, strlen(buf));
  } else return mm_error("fix2str: needs a real or a decimal number, and the number of digits after the point");
  stack_element e = pop(s);
  stack_element_free(&e);
  push_string(s, buf);
  return 0;
}

/* s -- x: the whole string must be one number */
static int op_str2num(Stack *s) {
  char *str;
  TRY(pop_string_arg(s, "str2num", &str));
  const char *p = str;
  while (isspace((unsigned char)*p)) p++;
  size_t len = strlen(p);
  while (len > 0 && isspace((unsigned char)p[len - 1])) len--;
  int ok = len > 0 && len < 400 && strspn(p, "0123456789+-.eE") >= len;
  double x = 0.0;
  if (ok) {
    char buf[400];
    memcpy(buf, p, len); buf[len] = '\0';
    char *end;
    x = strtod(buf, &end);
    ok = end != buf && *end == '\0' && isfinite(x);
  }
  if (!ok) {
    int rc = mm_error("str2num: \"%s\" is not a number", str);
    free(str);
    return rc;
  }
  free(str);
  push_real(s, x);
  return 0;
}

/* s -- s: without the blanks at either end */
static int op_strim(Stack *s) {
  char *str;
  TRY(pop_string_arg(s, "strim", &str));
  char *p = str;
  while (isspace((unsigned char)*p)) p++;
  size_t len = strlen(p);
  while (len > 0 && isspace((unsigned char)p[len - 1])) len--;
  p[len] = '\0';
  push_string(s, p);
  free(str);
  return 0;
}

/* s old new -- s: every occurrence of old replaced by new */
static int op_srep(Stack *s) {
  char *new_, *old, *str;
  TRY(pop_string_arg(s, "srep", &new_));
  if (pop_string_arg(s, "srep", &old) != 0) { free(new_); return -1; }
  if (pop_string_arg(s, "srep", &str) != 0) { free(new_); free(old); return -1; }
  int rc = 0;
  size_t lo = strlen(old), ln = strlen(new_), ls = strlen(str);
  if (lo == 0) rc = mm_error("srep: the text to replace is empty");
  else {
    size_t count = 0;
    for (const char *q = str; (q = strstr(q, old)) != NULL; q += lo) count++;
    if (ln > lo && count > (16000000 - ls) / (ln - lo)) rc = mm_error("srep: the result would be too long");
    else {
      char *out = xmalloc(ls + count * ln - count * lo + 1), *w = out;
      const char *q = str, *hit;
      while ((hit = strstr(q, old)) != NULL) {
        memcpy(w, q, (size_t)(hit - q)); w += hit - q;
        memcpy(w, new_, ln); w += ln;
        q = hit + lo;
      }
      strcpy(w, q);
      push_string(s, out);
      free(out);
    }
  }
  free(new_); free(old); free(str);
  return rc;
}

static const Op table[] = {
  { "scon", 2, op_scon, "Strings", "s1 s2 -- s1s2", "concatenate two strings", "\"foo\" \"bar\" scon" },
  { "substr", 3, op_substr, "Strings", "s start end -- sub", "substring from index start (0-based) up to end (exclusive)", "\"abcdef\" 1 3 substr" },
  { "s2l", 1, op_s2l, "Strings", "s -- s_lower", "convert string to lowercase", "\"Hello\" s2l" },
  { "s2u", 1, op_s2u, "Strings", "s -- s_upper", "convert string to uppercase", "\"Hello\" s2u" },
  { "slen", 1, op_slen, "Strings", "s -- n", "length of a string in bytes", "\"hello\" slen" },
  { "srev", 1, op_srev, "Strings", "s -- s_rev", "reverse string", "\"abc\" srev" },
  { "int2str", 1, op_int2str, "Strings", "x -- s", "integer part of x as a string", "123 int2str" },
  { "num2str", 1, op_num2str, "Strings", "x -- s", "a number as a string, written as the stack shows it (setprec, sfs); a decimal as it is stored", "pi num2str" },
  { "fix2str", 2, op_fix2str, "Strings", "x n -- s", "a number as a string with n digits after the point", "pi 2 fix2str" },
  { "str2num", 1, op_str2num, "Strings", "s -- x", "the number a string spells; blanks around it are allowed, anything else is an error", "\"12.5\" str2num" },
  { "spos", 2, op_spos, "Strings", "s sub -- n", "position of the first occurrence of sub in s, counted from 0; -1 if there is none", "\"abcdef\" \"cd\" spos" },
  { "srep", 3, op_srep, "Strings", "s s1 s2 -- s", "replace every occurrence of s1 in s by s2", "\"a-b-c\" \"-\" \"+\" srep" },
  { "strim", 1, op_strim, "Strings", "s -- s", "remove the blanks at both ends", "\"  abc  \" strim" },
  { "chr", 1, op_chr, "Strings", "n -- s", "the character with a code (Unicode, written as UTF-8)", "65 chr" },
  { "asc", 1, op_asc, "Strings", "s -- n", "the code of the first character of a string", "\"A\" asc" },
};

const Module mm41_mod_strings = {
  "strings", "1.1", "strings: joining, cutting, searching and replacing, case, character codes, numbers as text and back",
  table, (int)(sizeof table / sizeof table[0]), NULL, NULL, 0
};
