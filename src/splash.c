/*
 * This file is part of MM-41
 *
 * MM-41 is free software: you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option) any later
 * version. See <https://www.gnu.org/licenses/>.
 */

/* The splash: the name as a dot-matrix wordmark in an LCD frame, the
   version on the annunciator row, and the build and start times below. */

#ifndef BUILD_STAMP
#define BUILD_STAMP __DATE__ " " __TIME__
#endif

#include <stdio.h>        // for printf
#include <string.h>
#include <time.h>         // for localtime, strftime, time
#include "globals.h"      // for MM41_VERSION
#include "skins.h"        // for skin_pixel_text
#include "splash.h"       // for splash_screen

#define INNER 46

static void blank_row(void) { printf("   │%*s│\n", INNER, ""); }

void splash_screen(void) {
  time_t now = time(NULL);
  splash_screen_at(localtime(&now));
}

void splash_screen_at(const struct tm *lt) {
  char started[64], year[8], ann[INNER + 1];
  strftime(started, sizeof started, "%a %d %b %Y %H:%M", lt);
  strftime(year, sizeof year, "%Y", lt);

  /* The wordmark: a character is 6 pixels wide and 8 high, a cell holds 2 by 2
     pixels. Magnified twice, "MM-41" is 30 cells by 8 rows. A longer mark
     that would not fit the frame at that size is drawn at single size (3
     cells a character, 4 rows) in the middle of the same 8 rows, and one
     too long even for that is cut: the frame is never wider than its top. */
  const char *mark = (lt->tm_mon == 0 && lt->tm_mday == 1) ? "MEMORY LOST" : "MM-41";
  int len = (int)strlen(mark);
  int scale = len * 6 <= INNER ? 2 : 1;
  if (len * 3 * scale > INNER) len = INNER / (3 * scale);
  int cells = len * 3 * scale;
  int left = (INNER - cells) / 2, right = INNER - cells - left;
  int spare = 8 - 4 * scale;                               /* rows the smaller size leaves empty */
  char pre[64], post[64];
  snprintf(pre, sizeof pre, "   │%*s", left, "");
  snprintf(post, sizeof post, "%*s│", right, "");

  printf("\n");
  printf("   ┌──────────────────────────────────────────────┐\n");
  blank_row();
  for (int i = 0; i < spare / 2; i++) blank_row();
  skin_pixel_text(mark, len, scale, pre, post);
  for (int i = 0; i < spare - spare / 2; i++) blank_row();
  snprintf(ann, sizeof ann, " USER  RAD%*s", INNER - 10 - 1, "");
  {
    char tail[32]; snprintf(tail, sizeof tail, "%s  %s ", MM41_VERSION, year);
    size_t tl = strlen(tail);
    memcpy(ann + INNER - tl, tail, tl);
  }
  printf("   │%s│\n", ann);
  printf("   └──────────────────────────────────────────────┘\n");
  printf("     Mico's Matrix & Scalar RPN Calculator\n");
  printf("     help for the commands, help <name> for any one, q to quit\n");
  printf("\n");
  printf("     git %s · built %s · started %s\n", VERSION, BUILD_STAMP, started);
  printf("\n");
}
