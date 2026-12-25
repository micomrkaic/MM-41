/*
 * This file is part of MM-41
 *
 * MM-41 is free software: you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option) any later
 * version. See <https://www.gnu.org/licenses/>.
 */

/* bits: whole numbers as patterns of bits, after the Boolean logic of the
 * HP-41 Advantage Pac (and, behind it, the HP-16C).
 *
 * A number is taken as a word of `wsize` bits, 32 unless setwsize says
 * otherwise. MM-41's numbers are reals, which hold every whole number up to
 * 2^53 and not beyond, so 53 bits is the widest word there is. A command
 * takes a whole number from 0 to 2^wsize - 1, or a negative one down to
 * -2^(wsize-1), which stands for its two's complement; it leaves a number
 * from 0 to 2^wsize - 1, and `signed` reads such a result as a signed one
 * again. The number bases of the mathpac module show the patterns:
 * 255 2 >base, x >hex.
 */

#include "module.h"
#include "errors.h"
#include "stack.h"

#include <math.h>
#include <stdint.h>

#define TRY(e) do { if ((e) != 0) return -1; } while (0)

#define MAX_WSIZE 53

static int wsize = 32;

static uint64_t mask(void) { return (UINT64_C(1) << wsize) - 1; }

/* The word on top of the stack, popped. */
static int pop_word(Stack *s, const char *what, uint64_t *out) {
  double x;
  TRY(pop_real_arg(s, what, &x));
  double top = ldexp(1.0, wsize), low = -ldexp(1.0, wsize - 1);
  if (!(x == floor(x)) || !isfinite(x)) return mm_error("%s: %.17g is not a whole number", what, x);
  if (x < low || x >= top)
    return mm_error("%s: %.17g does not fit in a word of %d bits (%.0f to %.0f; setwsize changes the width)",
                    what, x, wsize, low, top - 1.0);
  *out = x < 0 ? (uint64_t)(x + top) : (uint64_t)x;
  return 0;
}

/* A count of bits on top of the stack, popped: a whole number from 0 to hi. */
static int pop_count(Stack *s, const char *what, const char *name, int hi, int *out) {
  double n;
  TRY(pop_real_arg(s, what, &n));
  if (!whole_in(n, 0.0, (double)hi)) return mm_error("%s: %s must be a whole number from 0 to %d", what, name, hi);
  *out = (int)n;
  return 0;
}

static void push_word(Stack *s, uint64_t w) { push_real(s, (double)(w & mask())); }

static int two_words(Stack *s, const char *what, uint64_t *a, uint64_t *b) {
  TRY(pop_word(s, what, b));
  TRY(pop_word(s, what, a));
  return 0;
}

static int op_band(Stack *s) { uint64_t a, b; TRY(two_words(s, "band", &a, &b)); push_word(s, a & b); return 0; }
static int op_bor(Stack *s)  { uint64_t a, b; TRY(two_words(s, "bor", &a, &b));  push_word(s, a | b); return 0; }
static int op_bxor(Stack *s) { uint64_t a, b; TRY(two_words(s, "bxor", &a, &b)); push_word(s, a ^ b); return 0; }
static int op_bnot(Stack *s) { uint64_t a; TRY(pop_word(s, "bnot", &a)); push_word(s, ~a); return 0; }

/* x n -- y */
static int op_shl(Stack *s) {
  int n; uint64_t a;
  TRY(pop_count(s, "shl", "the number of places", 64, &n));
  TRY(pop_word(s, "shl", &a));
  push_word(s, n >= wsize ? 0 : a << n);
  return 0;
}
static int op_shr(Stack *s) {
  int n; uint64_t a;
  TRY(pop_count(s, "shr", "the number of places", 64, &n));
  TRY(pop_word(s, "shr", &a));
  push_word(s, n >= wsize ? 0 : a >> n);
  return 0;
}

/* x n -- y: the bits that leave at one end come back at the other */
static int rotate(Stack *s, const char *what, int left) {
  int n; uint64_t a;
  TRY(pop_count(s, what, "the number of places", 1000000, &n));
  TRY(pop_word(s, what, &a));
  n %= wsize;
  if (!left) n = (wsize - n) % wsize;
  push_word(s, n == 0 ? a : (a << n) | (a >> (wsize - n)));
  return 0;
}
static int op_rol(Stack *s) { return rotate(s, "rol", 1); }
static int op_ror(Stack *s) { return rotate(s, "ror", 0); }

/* x n -- flag */
static int op_bit(Stack *s) {
  int n; uint64_t a;
  TRY(pop_count(s, "bit", "the bit", wsize - 1, &n));
  TRY(pop_word(s, "bit", &a));
  push_real(s, (double)((a >> n) & 1));
  return 0;
}

/* x -- n */
static int op_bitcount(Stack *s) {
  uint64_t a; int n = 0;
  TRY(pop_word(s, "bitcount", &a));
  for (; a; a &= a - 1) n++;
  push_real(s, (double)n);
  return 0;
}

/* x -- y: the word read as a two's complement number */
static int op_signed(Stack *s) {
  uint64_t a;
  TRY(pop_word(s, "signed", &a));
  double x = (double)a;
  if (a >> (wsize - 1)) x -= ldexp(1.0, wsize);
  push_real(s, x);
  return 0;
}

static int op_setwsize(Stack *s) {
  double x;
  TRY(pop_real_arg(s, "setwsize", &x));
  if (!whole_in(x, 1.0, (double)MAX_WSIZE))
    return mm_error("setwsize: the word size must be a whole number from 1 to %d (a real holds every whole number only up to 2^53)", MAX_WSIZE);
  wsize = (int)x;
  return 0;
}
static int op_wsize(Stack *s) { push_real(s, (double)wsize); return 0; }

static const Op table[] = {
  { "band", 2, op_band, "Integer logic", "i j -- k", "bitwise and of two whole numbers", "12 10 band" },
  { "bor", 2, op_bor, "Integer logic", "i j -- k", "bitwise or", "12 10 bor" },
  { "bxor", 2, op_bxor, "Integer logic", "i j -- k", "bitwise exclusive or", "12 10 bxor" },
  { "bnot", 1, op_bnot, "Integer logic", "i -- k", "every bit of the word inverted", "0 bnot" },
  { "shl", 2, op_shl, "Integer logic", "i places -- k", "shift left; the bits pushed out of the word are lost", "1 4 shl" },
  { "shr", 2, op_shr, "Integer logic", "i places -- k", "shift right, zeros coming in at the top", "256 4 shr" },
  { "rol", 2, op_rol, "Integer logic", "i places -- k", "rotate left: the bits pushed out at the top come back at the bottom", "2147483649 1 rol" },
  { "ror", 2, op_ror, "Integer logic", "i places -- k", "rotate right", "1 1 ror" },
  { "bit", 2, op_bit, "Integer logic", "i k -- flag", "bit k of the word, bit 0 being the lowest", "5 2 bit" },
  { "bitcount", 1, op_bitcount, "Integer logic", "i -- n", "the number of bits that are set", "255 bitcount" },
  { "signed", 1, op_signed, "Integer logic", "i -- x", "the word read as a signed number (two's complement): the top bit counts as negative", "4294967295 signed" },
  { "setwsize", 1, op_setwsize, "Integer logic", "n --", "set the word size in bits, 1 to 53 (32 at the start)", "16 setwsize" },
  { "wsize", 0, op_wsize, "Integer logic", "-- n", "the word size in bits", "wsize" },
};

const Module mm41_mod_bits = {
  "bits", "1.0", "whole numbers as bit patterns: and, or, xor, not, shifts, rotations and bit tests in a word of 1 to 53 bits",
  table, (int)(sizeof table / sizeof table[0]), NULL, NULL, 0
};
