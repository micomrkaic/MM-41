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

#ifndef GLOBALS_H
#define GLOBALS_H

#include <stdbool.h>
#include <gsl/gsl_rng.h>
#include "stack.h"

#define MM41_VERSION "2.10.1"
#define MAX_PATH 2048

#define HISTORY_FILE ".rpn_history"
#define WORDS_FILE  "user_words.txt"
#define REGISTERS_FILE "registers.txt"
#define CONFIG_FILE "config.txt"
#define STACK_FILE "stack_backup.dat"

/* Per-user file paths, resolved at run time from $XDG_CONFIG_HOME or $HOME
   (previously baked in at compile time, which broke installs for other
   users and the test sandbox). The directory is created on first use.
   The returned string lives in a small ring of static buffers. */
const char *app_path(const char *file);

#define CONFIG_PATH      app_path(CONFIG_FILE)
#define WORDS_PATH       app_path(WORDS_FILE)
#define REGISTERS_PATH   app_path(REGISTERS_FILE)
#define HISTORY_PATH     app_path(HISTORY_FILE)
#define STACK_PATH       app_path(STACK_FILE)

extern gsl_rng * global_rng;

extern char tax_setting[96];        /* "tax = si all 2 0 12" in config.txt: schedule, status, children, dependants, periods */
extern char holiday_calendar[64];   /* "holidays = us" in config.txt; the dates module loads it on first use */
extern bool fixed_point;
extern bool verbose_mode;
extern bool batch_mode;           /* set in main: -e, -f, or stdin not a terminal */

/* numerical-methods state (the numerics module uses it; `tol` is saved in config.txt) */
#define DEFAULT_TOL 1e-10
extern double num_tol;            /* set by 'tol' */
extern long   num_evals;          /* function evaluations in the last call */
extern double num_last_err;       /* error estimate of the last integrate */
extern bool completed_batch;
extern bool test_flag;
extern bool skip_stack_printing;
extern bool stop_on_error;        /* -x: the first error ends the run */
extern bool quiet_mode;           /* -q: no final stack */
extern bool print_top_mode;       /* -p: print the top plainly at the end */
extern int  exit_status;          /* set by `n exit`; -1 if not */
extern int print_precision;
extern char path_to_data_and_programs[MAX_PATH];


int set_print_precision(Stack* stack);
void swap_fixed_scientific(void);
void save_config(const char* filename);
int load_config(const char* filename);

#endif // GLOBALS_H

