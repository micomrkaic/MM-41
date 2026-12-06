/*
 * This file is part of MM-41
 *
 * MM-41 is free software: you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option) any later
 * version. See <https://www.gnu.org/licenses/>.
 */

/* view and edit: a matrix (or the registers, or the words) as a table in the
   pager, and as a text file in your own editor. */

#ifndef MM41_VIEWEDIT_H
#define MM41_VIEWEDIT_H

#include "stack.h"
#include <stdbool.h>
#include <stddef.h>

/* ---- shared with the registers module (viewregs, editregs) ---- */

/* A growing text. */
typedef struct { char *s; size_t len, cap; } ViewBuf;
void viewbuf_printf(ViewBuf *b, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void viewbuf_free(ViewBuf *b);

/* Show a table under a one-line title: printed as it is when it fits the
   screen or there is no terminal, otherwise through the pager ($PAGER,
   less). less gets the title as its prompt, scrolls long lines sideways
   instead of wrapping them, `shift` characters at a time (a column), and
   from version 600 holds the first header_lines lines and header_cols
   columns of the table in place. */
void view_show(const char *title, const char *table, int header_lines, int header_cols, int shift);

/* A private directory for the file being edited, and the file's path in it.
   The caller frees both; edit_cleanup removes the file and the directory
   unless `keep` (a text that could not be read back is left for the user). */
char *edit_make_dir(const char *what);
char *edit_path(const char *dir, const char *name);
void edit_cleanup(char *dir, char *path, bool keep);

/* Run the editor ($VISUAL, $EDITOR, or vi at a terminal) on a file and wait.
   0: it finished; 1: it reported a failure (the edit is abandoned);
   -1: there is none to run (the error has been reported). */
int edit_run(const char *what, const char *path);

/* ---- the commands ---- */
int op_view(Stack *stack);        /* x -- x */
int op_edit(Stack *stack);        /* M -- M' */
int op_editnew(Stack *stack);     /* -- M */
int op_editwords(Stack *stack);   /* -- */
int op_editword(Stack *stack);    /* "name" -- */

#endif
