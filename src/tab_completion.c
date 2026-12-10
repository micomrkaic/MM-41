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

#include <dirent.h>
#include <readline/readline.h>  // for rl_completion_matches, rl_line_buffer
#include <stdio.h>
#include <stdlib.h>
#include <string.h>             // for strdup, strncmp, NULL, strlen
#include "globals.h"            // for app_path
#include "help.h"               // for help_topic_name
#include "manual.h"
#include "tutor.h"             // for manual_titles
#include "skins.h"              // for skin_name
#include "module.h"             // for modules_count, module_at
#include "ops.h"                // for ops, n_ops
#include "tab_completion.h"     // for function_name_completion
#include "words.h"              // for user_word, word_modules
#include "errors.h"

/* Names of the files in the config directory's `sub` folder that end in
   `ext`, without the extension; collected once per completion. */
static char **dir_names(const char *sub, const char *ext, int *count) {
  *count = 0;
  DIR *d = opendir(app_path(sub));
  if (!d) return NULL;
  char **v = NULL; int cap = 0;
  struct dirent *e;
  size_t el = strlen(ext);
  while ((e = readdir(d)) != NULL) {
    size_t l = strlen(e->d_name);
    if (l <= el || strcmp(e->d_name + l - el, ext) != 0) continue;
    if (*count == cap) { cap = cap ? 2 * cap : 16; v = xrealloc(v, (size_t)cap * sizeof *v); }
    v[(*count)++] = xstrndup(e->d_name, l - el);
  }
  closedir(d);
  return v;
}

static char **names; static int n_names, name_index;

static char *name_generator(const char *text, int state) {
  if (!state) name_index = 0;
  size_t len = strlen(text);
  while (name_index < n_names) {
    const char *c = names[name_index++];
    if (strncmp(c, text, len) == 0) return strdup(c);
  }
  return NULL;
}

static void free_names(void) {
  for (int i = 0; i < n_names; i++) free(names[i]);
  free(names); names = NULL; n_names = 0;
}

/* After `use `: the word modules in the config directory. After `unuse `:
   the ones loaded. After `usehol `: the rule sets and the calendar files.
   After load, run and batch: file names (readline's own completion). */
static void add_name(const char *n) {
  for (int i = 0; i < n_names; i++) if (strcmp(names[i], n) == 0) return;
  names = xrealloc(names, (size_t)(n_names + 1) * sizeof *names);
  names[n_names++] = xstrdup(n);
}

/* After `help `: commands, words, modules, topics and categories. */
static void help_candidates(void) {
  for (int i = 0; i < n_ops; i++) add_name(ops[i].name);
  for (int i = 0; i < word_count; i++) add_name(words[i].name);
  for (int i = 0; i < macro_count; i++) add_name(macros[i].name);
  for (int i = 0; i < modules_count(); i++) add_name(module_at(i)->name);
  for (int i = 0; i < word_module_count; i++) add_name(word_modules[i].name);
  for (int i = 0; help_topic_name(i); i++) add_name(help_topic_name(i));
  for (int i = 0; i < n_ops; i++) if (ops[i].cat) add_name(ops[i].cat);
}

static char **argument_completion(const char *word, size_t wl, const char *text, int *handled) {
  free_names();
  *handled = 1;
  if (!strncmp(word, "help", wl) && wl == 4) {
    help_candidates();
  } else if (!strncmp(word, "use", wl) && wl == 3) {
    names = dir_names("modules", ".mm", &n_names);
  } else if (!strncmp(word, "unuse", wl) && wl == 5) {
    names = xcalloc((size_t)word_module_count + 1, sizeof *names);
    for (int i = 0; i < word_module_count; i++) names[n_names++] = xstrdup(word_modules[i].name);
  } else if (!strncmp(word, "manual", wl) && wl == 6) {
    char *titles[128]; int nt = manual_titles(titles, 128);
    for (int i = 0; i < nt; i++) { add_name(titles[i]); free(titles[i]); }
  } else if (!strncmp(word, "skin", wl) && wl == 4) {
    for (int i = 0; i < SKIN_COUNT; i++) add_name(skin_name(i));
  } else if (!strncmp(word, "view", wl) && wl == 4) {
    add_name("regs"); add_name("words");
  } else if (!strncmp(word, "edit", wl) && wl == 4) {
    add_name("regs"); add_name("words"); add_name("new");
    for (int i = 0; i < word_count; i++) add_name(words[i].name);
  } else if ((!strncmp(word, "tutor", wl) && wl == 5) || (!strncmp(word, "examples", wl) && wl == 8)) {
    char *titles[64]; int nt = tutor_titles(titles, 64);
    for (int i = 0; i < nt; i++) { add_name(titles[i]); free(titles[i]); }
    if (wl == 5) { add_name("list"); add_name("reset"); } else { add_name("all"); }
  } else if (!strncmp(word, "usehol", wl) && wl == 6) {
    int nf; char **f = dir_names("holidays", ".txt", &nf);
    names = xcalloc((size_t)nf + 2, sizeof *names);
    names[n_names++] = xstrdup("us"); names[n_names++] = xstrdup("si");
    for (int i = 0; i < nf; i++) names[n_names++] = f[i];
    free(f);
  } else if ((!strncmp(word, "usetax", wl) && wl == 6) || (!strncmp(word, "taxfile", wl) && wl == 7)) {
    extern const char *const mm41_tax_builtin[][2];     /* the schedules compiled in (salary.c) */
    if (wl == 6) {
      add_name("us"); add_name("si");
      int nf; char **f = dir_names("tax", ".txt", &nf);
      for (int i = 0; i < nf; i++) { add_name(f[i]); free(f[i]); }
      free(f);
    }
    for (int i = 0; mm41_tax_builtin[i][0]; i++) add_name(mm41_tax_builtin[i][0]);
  } else if (!strncmp(word, "filing", wl) && wl == 6) {
    add_name("single"); add_name("mfj"); add_name("mfs"); add_name("hoh");
  } else if ((!strncmp(word, "load", wl) && wl == 4) || (!strncmp(word, "run", wl) && wl == 3) ||
             (!strncmp(word, "batch", wl) && wl == 5)) {
    rl_attempted_completion_over = 0;                   /* let readline complete a file name */
    return NULL;
  } else {
    *handled = 0;
    return NULL;
  }
  rl_attempted_completion_over = 1;
  return rl_completion_matches(text, name_generator);
}

char* function_name_generator(const char* text, int state) {
  static int phase;  // 0 = builtins, 1 = user words, 2 = macros
  static int index;
  static int len;


  if (!state) {
    phase = 0;
    index = 0;
    len = strlen(text);
  }

  while (phase < 3) {
    const char* candidate = NULL;
    (void) candidate;

    switch (phase) {
    case 0:
      while (index < n_ops) {
	const char* fn = ops[index++].name;
	if (strncmp(fn, text, len) == 0) {
	  return strdup(fn);
	}
      }
      break;

    case 1:
      while (index < word_count) {
	const char* name = words[index++].name;
	if (strncmp(name, text, len) == 0) {
	  return strdup(name);
	}
      }
      break;

    case 2:
      while (index < macro_count) {
	const char* name = macros[index++].name;
	if (strncmp(name, text, len) == 0) {
	  return strdup(name);
	}
      }
      break;
    }

    // Advance to next phase
    phase++;
    index = 0;
  }

  return NULL;
}

const char *(*completion_quoted_name)(int i) = NULL;

char** function_name_completion(const char* text, int start, int end) {
  (void)end;
  /* "ra<TAB>: the name of a register, if one begins so */
  if (start > 0 && rl_line_buffer[start - 1] == '"' && completion_quoted_name) {
    free_names();
    size_t tl = strlen(text);
    const char *n;
    for (int i = 0; (n = completion_quoted_name(i)) != NULL; i++)
      if (strncmp(n, text, tl) == 0) add_name(n);
    if (n_names) { rl_attempted_completion_over = 1; return rl_completion_matches(text, name_generator); }
    return NULL;
  }
  /* `use co<TAB>`: the first word of the line takes a name -- complete that */
  {
    const char *p = rl_line_buffer;
    while (*p == ' ' || *p == '\t') p++;
    const char *e = p;
    while (*e && *e != ' ' && *e != '\t') e++;
    if (*e && p + (e - p) < rl_line_buffer + start) {
      const char *a = e;
      while (*a == ' ' || *a == '\t') a++;
      if (a == rl_line_buffer + start) {
        int handled;
        char **m = argument_completion(p, (size_t)(e - p), text, &handled);
        if (handled) return m;
      }
    }
  }
  // Complete only if at the beginning of the line or after space
  if (start == 0 || rl_line_buffer[start - 1] == ' ') {
    return rl_completion_matches(text, function_name_generator);
  }
  return NULL;
}


