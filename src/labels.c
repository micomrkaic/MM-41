/*
 * This file is part of MM-41
 *
 * MM-41 is free software: you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option) any later
 * version. See <https://www.gnu.org/licenses/>.
 */

/* Display labels (labels.h): what the last command left, by name. */

#include "labels.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#define MAX_LABELS 8

bool labels_on = true;

/* What the last command left: `count` items ending at the top of a stack
   that was `depth` deep; name[k] labels the k-th of them from below, and an
   empty name means that item is shown bare. */
int labels_count;
static int last_depth;
static char last_name[MAX_LABELS][PICTURE_NAME];

static bool live;

/* Whether a command has labels to leave is a property of its stack picture,
   and commands run by the million inside a loop: the answer is worked out
   once for each and remembered. 0: not looked at yet; 1: none; 2: some. */
unsigned char *labels_kind;
int labels_kind_size;

void labels_live(bool yes) { live = yes; }

void labels_reset(void) {
  free(labels_kind);
  labels_kind = NULL;
  labels_kind_size = 0;
  labels_count = 0;
}

static int side(const char *text, size_t len, char names[PICTURE_MAX][PICTURE_NAME], bool *open) {
  int n = 0;
  size_t i = 0;
  while (i < len) {
    while (i < len && isspace((unsigned char)text[i])) i++;
    size_t start = i;
    while (i < len && !isspace((unsigned char)text[i])) i++;
    if (i == start) break;
    size_t l = i - start;
    if (l == 3 && strncmp(text + start, "...", 3) == 0) { *open = true; continue; }
    if (n < PICTURE_MAX) {
      if (l >= PICTURE_NAME) l = PICTURE_NAME - 1;
      memcpy(names[n], text + start, l);
      names[n][l] = '\0';
      n++;
    }
  }
  return n;
}

bool stack_picture(const char *effect, char in[PICTURE_MAX][PICTURE_NAME], int *n_in,
                   char out[PICTURE_MAX][PICTURE_NAME], int *n_out, bool *open) {
  *n_in = 0; *n_out = 0; *open = false;
  const char *dash = effect ? strstr(effect, "--") : NULL;
  if (!dash) return false;
  *n_in = side(effect, (size_t)(dash - effect), in, open);
  *n_out = side(dash + 2, strlen(dash + 2), out, open);
  return true;
}

/* A name fit to stand beside a value: letters, digits, _ ' and the brackets
   of Re(z). What reads as arithmetic (y*x/100, of the percent keys) is a
   description of the value and not its name. */
static bool plain_name(const char *s) {
  if (!*s) return false;
  for (; *s; s++)
    if (!isalnum((unsigned char)*s) && !strchr("_'()", *s)) return false;
  return true;
}

/* The labels of a picture: an item is labelled when its name is plain and
   is not one of the names on the way in -- what a command hands back as it
   got it (the x of dup, the a and b of swap, the A of dim) is not its
   result. Fewer than two items out need no telling apart. */
static int labels_from(const char *effect, char name[MAX_LABELS][PICTURE_NAME]) {
  char in[PICTURE_MAX][PICTURE_NAME], out[PICTURE_MAX][PICTURE_NAME];
  int n_in, n_out;
  bool open;
  if (!stack_picture(effect, in, &n_in, out, &n_out, &open) || open) return 0;
  if (n_out < 2 || n_out > MAX_LABELS) return 0;
  bool any = false;
  for (int k = 0; k < n_out; k++) {
    bool given = false;
    for (int j = 0; j < n_in && !given; j++) given = strcmp(in[j], out[k]) == 0;
    if (!given && plain_name(out[k])) { strcpy(name[k], out[k]); any = true; }
    else name[k][0] = '\0';
  }
  return any ? n_out : 0;
}

void labels_note_command(int idx, const Stack *s) {
  labels_count = 0;
  if (idx < 0 || idx >= n_ops) return;
  if (labels_kind_size != n_ops) {
    labels_reset();
    labels_kind = calloc((size_t)n_ops, 1);
    if (!labels_kind) return;                     /* no room: no labels, and nothing else is lost */
    labels_kind_size = n_ops;
  }
  if (labels_kind[idx] == 1) return;
  int n = labels_from(ops[idx].effect, last_name);
  labels_kind[idx] = n ? 2 : 1;
  if (n == 0 || s->top + 1 < n) return;
  labels_count = n;
  last_depth = s->top + 1;
}

const char *label_of(const Stack *s, int i) {
  if (!live || !labels_on || labels_count == 0 || s->top + 1 != last_depth) return NULL;
  int k = i - (last_depth - labels_count);
  if (k < 0 || k >= labels_count || !last_name[k][0]) return NULL;
  return last_name[k];
}
