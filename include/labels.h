/*
 * This file is part of MM-41
 *
 * MM-41 is free software: you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option) any later
 * version. See <https://www.gnu.org/licenses/>.
 */

#ifndef LABELS_H
#define LABELS_H

/* Display labels: the names of what the last command left, shown beside the
 * stack items in the listing that follows the line at the prompt.
 *
 *     MM-41>> [5.1 4.9 5.6 5.8] [6.0 6.3 5.9 6.8 7.1] ttest2
 *     [0] ℝ tstat: -3.425572
 *     [1] ℝ df: 6.983423
 *     [2] ℝ p: 0.011092
 *
 * The names are the right-hand side of the command's stack picture, the one
 * its entry in the command table already carries (x y -- tstat df p). They
 * belong to the display and not to the values, as on the HP-41, where a
 * label was text in the ALPHA register shown over a bare number in X: the
 * stack holds what it held, and nothing has to follow the items around.
 *
 * So there is one small record and no second stack. Every token clears the
 * record before it runs; a command that succeeds may set it again. Only the
 * last token of a line can therefore leave labels, and the next line's
 * first token takes them away.
 */

#include <stdbool.h>
#include "ops.h"
#include "stack.h"

#define PICTURE_MAX 16            /* items on one side of a stack picture */
#define PICTURE_NAME 32

extern bool labels_on;            /* the setting (the labels command; config.txt) */

/* The two calls below are made for every token and every command, by the
   million inside a loop, so the usual case (a command with nothing to name)
   is settled here without a call. */
extern int labels_count;                  /* items the record names; 0: none */
extern unsigned char *labels_kind;        /* per command: 0 not looked at, 1 no labels, 2 some */
extern int labels_kind_size;
void labels_note_command(int op_index, const Stack *s);

static inline void labels_clear(void) { labels_count = 0; }          /* before every token */
static inline void labels_note(int op_index, const Stack *s) {       /* after a command that succeeded */
  if (op_index >= 0 && op_index < labels_kind_size && labels_kind[op_index] == 1) labels_count = 0;
  else labels_note_command(op_index, s);
}
void labels_reset(void);                              /* the command table was rebuilt */
void labels_live(bool yes);                           /* the listing being printed is the prompt's */
const char *label_of(const Stack *s, int i);          /* the label of stack item i, or NULL */

/* A stack picture taken apart: "x y -- tstat df p" gives two names in and
   three out. Returns false when there is no "--" in it. *open is set when a
   side holds "...", a number of items that the picture does not fix. */
bool stack_picture(const char *effect, char in[PICTURE_MAX][PICTURE_NAME], int *n_in,
                   char out[PICTURE_MAX][PICTURE_NAME], int *n_out, bool *open);

#endif
