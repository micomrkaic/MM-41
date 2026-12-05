/*
 * This file is part of MM-41
 *
 * MM-41 is free software: you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option) any later
 * version. See <https://www.gnu.org/licenses/>.
 */

/* Time arithmetic in H.MMSS (HP-41 HMS, HR, HMS+, HMS-, TIME) and a stopwatch. */

#ifndef MM41_HMS_H
#define MM41_HMS_H

#include "stack.h"

int op_hms(Stack *s);          /* x -- h.mmss */
int op_hr(Stack *s);           /* h.mmss -- x */
int op_hms_plus(Stack *s);     /* a b -- h.mmss */
int op_hms_minus(Stack *s);    /* a b -- h.mmss */
int op_hms_to_str(Stack *s);   /* h.mmss -- "HH:MM:SS" */
int op_str_to_hms(Stack *s);   /* "HH:MM[:SS]" -- h.mmss */
int op_time(Stack *s);         /* -- h.mmss */
int op_runsw(Stack *s);        /* -- */
int op_stopsw(Stack *s);       /* -- */
int op_rclsw(Stack *s);        /* -- h.mmss */
int op_clrsw(Stack *s);        /* -- */

#endif
