# --- portability knobs (Linux + macOS) ---
SHELL      := /bin/sh
APP        ?= mm41

# Build mode: release | asan | ubsan | harden
MODE       ?= release

# Default to user-local install to avoid sudo (/usr/local still available via install-system)
PREFIX     ?= $(HOME)/.local
BINDIR     ?= $(PREFIX)/bin
MANDIR     ?= $(PREFIX)/share/man/man1
DOCDIR     ?= $(PREFIX)/share/doc/mm41
DOCS        = README.md MANUAL.md COMMANDS.md CHANGES.md LICENSE doc/mm41-manual.pdf doc/mm41-manual.txt

# Respect XDG on Linux; fall back to ~/.config on macOS/Linux
CONFIG_HOME  ?= $(if $(XDG_CONFIG_HOME),$(XDG_CONFIG_HOME),$(HOME)/.config)
APP_CONF_DIR := $(CONFIG_HOME)/$(APP)

INSTALL    ?= install
MKDIR_P    ?= mkdir -p

# Config files live in data/
DATA_DIR := data
CONFIG_FILES := config.txt
CONFIG_SRC  := $(addprefix $(DATA_DIR)/,$(CONFIG_FILES))
WORD_MODULES := $(wildcard $(DATA_DIR)/modules/*.mm)
HOLIDAY_FILES := $(wildcard $(DATA_DIR)/holidays/*.txt)

# Compiler and base flags
CC       ?= gcc
CFLAGS   ?= -g -std=c17 -Wall -Wextra -Werror -Wpedantic -Iinclude -Ivendor/decNumber -fno-common
LDFLAGS  ?= -rdynamic   # export symbols to shared-object modules
LDLIBS   ?= -lgsl -lgslcblas -lreadline -lm -ldl

# Auto-deps: generate .d files per source (write alongside .o)
DEPFLAGS = -MMD -MP -MF $(@:.o=.d) -MT $@

# macOS: GSL comes from Homebrew (keg at `brew --prefix gsl`, /opt/homebrew on
# Apple silicon, /usr/local on Intel), and a shared-object module may refer to
# symbols of the calculator that only exist at load time.
UNAME_S ?= $(shell uname -s)
PLATFORM_CFLAGS  :=
PLATFORM_LDFLAGS :=
SHARED_LDFLAGS   :=
ifeq ($(UNAME_S),Darwin)
  GSL_PREFIX       := $(shell brew --prefix gsl 2>/dev/null || echo /opt/homebrew/opt/gsl)
  PLATFORM_CFLAGS  += -isystem $(GSL_PREFIX)/include
  PLATFORM_LDFLAGS += -L$(GSL_PREFIX)/lib
  SHARED_LDFLAGS   += -undefined dynamic_lookup
endif
CFLAGS  += $(PLATFORM_CFLAGS)
LDFLAGS += $(PLATFORM_LDFLAGS)

# Directories (mode-specific outputs)
SRC_DIR = src
INC_DIR = include
BIN_DIR = bin/$(MODE)
OBJ_DIR = build/$(MODE)

# --- Git version header (reliable + rebuilds when git state changes) ---
GIT_HEADER := $(OBJ_DIR)/git_version.h
GIT_HASH   := $(shell git rev-parse --short HEAD 2>/dev/null)
GIT_DIRTY  := $(shell git diff-index --quiet HEAD -- 2>/dev/null || echo -dirty)
GIT_VERSION:= $(GIT_HASH)$(GIT_DIRTY)

# Force-include the generated header in every compile
CPPFLAGS += -include $(GIT_HEADER) -DMM41_DOCDIR='"$(DOCDIR)"' -DHAVE_STDBOOL_H=1 -DHAVE_STDINT_H=1


# Executable (mode-specific)
TARGET = $(BIN_DIR)/$(APP)

# -------- Modules --------
# Each built-in module is a directory modules/<name>/ exporting one `Module`
# struct (see include/module.h). MODULES chooses which are compiled in;
# the registry table is generated from the list. The core is always built.
MODULES ?= decimal finance complex special stat random ode survival income plot matrices numerics mathpac bits nav strings registers dates programs
MODULE_SRCS := $(foreach m,$(MODULES),$(wildcard modules/$(m)/*.c))
MODULE_TABLE := $(OBJ_DIR)/module_table.c
CFLAGS += $(foreach m,$(MODULES),-Imodules/$(m))

# Vendored libraries: compiled with relaxed warnings and without UBSan (decNumber
# relies on type punning and shifts that UBSan reports but that are benign)
VENDOR_SRCS := vendor/decNumber/decNumber.c vendor/decNumber/decContext.c

# Sources / objects / deps
SRCS := $(wildcard $(SRC_DIR)/*.c) $(MODULE_SRCS) $(VENDOR_SRCS)
OBJS := $(patsubst $(SRC_DIR)/%.c,$(OBJ_DIR)/%.o,$(wildcard $(SRC_DIR)/*.c)) \
        $(patsubst modules/%.c,$(OBJ_DIR)/modules/%.o,$(MODULE_SRCS)) \
        $(patsubst vendor/%.c,$(OBJ_DIR)/vendor/%.o,$(VENDOR_SRCS)) \
        $(OBJ_DIR)/module_table.o $(OBJ_DIR)/tutor_text.o $(OBJ_DIR)/tax_text.o
DEPS := $(OBJS:.o=.d)

# -------- Mode flags (applied only when MODE matches) --------
# float-cast-overflow is not part of -fsanitize=undefined: it reports a double
# converted to an integer type it does not fit in, which is how a number typed
# at the prompt becomes a wild count or index.
ifeq ($(MODE),asan)
  CFLAGS  += -O1 -g3 -fno-omit-frame-pointer -fsanitize=address,undefined,float-cast-overflow
  LDFLAGS += -fsanitize=address,undefined,float-cast-overflow
endif

ifeq ($(MODE),ubsan)
  CFLAGS  += -O1 -g3 -fno-omit-frame-pointer -fsanitize=undefined,float-cast-overflow
  LDFLAGS += -fsanitize=undefined,float-cast-overflow
endif

ifeq ($(MODE),harden)
  CFLAGS  += -O1 -g3 -D_FORTIFY_SOURCE=2 -fno-omit-frame-pointer \
             -Wformat=2 -Wformat-truncation -Wformat-overflow \
             -Wstringop-overflow=2 -Wstringop-truncation \
             -Warray-bounds=2 -Wshadow -Wcast-qual -Wwrite-strings \
             -Wstrict-prototypes -Wmissing-prototypes -Wvla
endif

# -------- Debug/safety convenience targets --------
.PHONY: asan ubsan harden scan-unsafe test-asan

.PHONY: default
default: MODE=release
default: all

asan:
	$(MAKE) MODE=asan all

ubsan:
	$(MAKE) MODE=ubsan all

harden:
	$(MAKE) MODE=harden all

# Quick triage: grep for unsafe string APIs (ripgrep required)
scan-unsafe:
	@echo "Scanning for high-risk string calls..."
	@rg -n '\b(strcpy|strcat|sprintf|vsprintf|gets)\b' $(SRC_DIR) $(INC_DIR) || true
	@echo
	@echo "Scanning for medium-risk calls (audit each use)..."
	@rg -n '\b(strncpy|strncat|snprintf|vsnprintf|memcpy|memmove)\b' $(SRC_DIR) $(INC_DIR) || true

# Abuse tests under ASan build
test-asan: asan
	@echo "Running ASan abuse tests..."
	@python3 -c 'import random,string; \
	[print("".join(random.choice(string.printable) for _ in range(random.randint(0,4000)))) for __ in range(2000)]' \
	| "bin/asan/$(APP)" >/dev/null || true

	@python3 -c 'import random,string; [print("".join(random.choice(string.printable) for _ in range(random.randint(0,4000)))) for __ in range(2000)]' \
	| "bin/asan/$(APP)" >/dev/null || true

	@echo "Done. If ASan found anything, you already saw the stack trace."

# -------- Functional test harness --------
# `make test` builds the ASan binary and runs tests/run_tests.sh against it,
# so every functional test also gets leak/UB checking for free. Exit status
# is nonzero if any case fails, so this is CI-usable.
.PHONY: test
test: asan examples/modules/hello/hello.so
	@bash tests/run_tests.sh
	@ASAN_OPTIONS=detect_leaks=0 sh tests/run_golden.sh bin/asan/mm41
	@ASAN_OPTIONS=detect_leaks=0 sh tests/run_scripts.sh bin/asan/mm41
	@ASAN_OPTIONS=detect_leaks=0 sh tests/run_edit.sh bin/asan/mm41
	@ASAN_OPTIONS=detect_leaks=0 sh tests/run_session.sh bin/asan/mm41
	@ASAN_OPTIONS=detect_leaks=0 ./bin/asan/mm41 --tutor-check >/dev/null 2>&1 && echo "tutor: every lesson holds" || { ./bin/asan/mm41 --tutor-check 2>&1 | grep -E '^(chapter|tutor:)'; exit 1; }
	@ASAN_OPTIONS=detect_leaks=0 ./bin/asan/mm41 --audit-pictures >/dev/null 2>&1 && echo "pictures: every stack picture that can be checked holds" || { ASAN_OPTIONS=detect_leaks=0 ./bin/asan/mm41 --audit-pictures 2>&1 >/dev/null | grep -E '^pictures?:'; exit 1; }

golden: all examples/modules/hello/hello.so
	@sh tests/run_golden.sh $(TARGET)

examples/modules/hello/hello.so: examples/modules/hello/hello.c include/module.h include/ops.h
	$(MAKE) --no-print-directory shared-module DIR=examples/modules/hello

# -------- Rules --------
# The calculator for the browser: docs/mm41.js and docs/mm41.wasm, which with
# docs/index.html are the page (see web/README.md). Needs Emscripten; GSL is
# compiled for it the first time.
.PHONY: web web-test
web: $(MODULE_TABLE) $(OBJ_DIR)/tutor_text.c $(OBJ_DIR)/tax_text.c $(GIT_HEADER)
	sh web/build.sh $(MODULE_TABLE) $(OBJ_DIR)/tutor_text.c $(OBJ_DIR)/tax_text.c $(GIT_HEADER)

web-test:
	node web/test.mjs
	node web/page.test.mjs

# The slower checks, not part of `make test` (see tests/README.md):
#   make fuzz    random sessions and damaged files under the sanitizers
#   make nomem   every command with its allocations failed one at a time
FUZZ_N ?= 2000
.PHONY: fuzz nomem
fuzz: asan
	python3 tests/fuzz.py -n $(FUZZ_N)
	python3 tests/fuzz.py -n $(FUZZ_N) --files

nomem: asan
	python3 tests/nomem.py
	python3 tests/nomem.py --scope all

.PHONY: all install install-system uninstall clean doc docs manual

# Regenerate git version header when HEAD or index changes
# Rebuild when HEAD changes (new commit) or refs change (branch moves / packed-refs updates)
$(GIT_HEADER): .git/HEAD $(wildcard .git/packed-refs .git/refs/heads/*)
	@$(MKDIR_P) "$(@D)"
	@ver=$$(git rev-parse --short HEAD 2>/dev/null || echo unknown); \
	  dirty=$$(git diff --no-ext-diff --quiet --ignore-submodules -- 2>/dev/null || echo -dirty); \
	  tmp="$@.tmp"; \
	  { printf '%s\n' '#pragma once' "#define VERSION \"$$ver$$dirty\""; } > "$$tmp"; \
	  if [ ! -f "$@" ] || ! cmp -s "$$tmp" "$@"; then mv "$$tmp" "$@"; else rm -f "$$tmp"; fi

# $(GIT_HEADER): .git/HEAD .git/index
# 	@$(MKDIR_P) "$(@D)"
# 	@printf '%s\n' \
# 	  '#pragma once' \
# 	  '#define VERSION "$(GIT_VERSION)"' \
# 	  > "$@"

all: $(TARGET)

# Link
$(TARGET): $(OBJS)
	@$(MKDIR_P) "$(@D)"
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

# Compile (+ auto header deps)
$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c $(GIT_HEADER)
	@$(MKDIR_P) "$(@D)"
	$(CC) $(CFLAGS) $(CPPFLAGS) $(DEPFLAGS) -c $< -o $@

$(OBJ_DIR)/modules/%.o: modules/%.c $(GIT_HEADER)
	@$(MKDIR_P) "$(@D)"
	$(CC) $(CFLAGS) $(CPPFLAGS) $(DEPFLAGS) -c $< -o $@

$(OBJ_DIR)/vendor/%.o: vendor/%.c
	@$(MKDIR_P) "$(@D)"
	$(CC) $(filter-out -Werror -Wpedantic -Wextra,$(CFLAGS)) -w -fno-sanitize=undefined -DDECNUMDIGITS=34 -DHAVE_STDINT_H=1 -MMD -MP -MF $(@:.o=.d) -MT $@ -c $< -o $@

# The registry table: the core first, then the modules in MODULES order.
# Regenerated on every run but only touched when the list changes.
.PHONY: FORCE
$(MODULE_TABLE): FORCE
	@$(MKDIR_P) "$(@D)"
	@{ echo '/* generated by make from MODULES="$(MODULES)" */'; \
	   echo '#include "module.h"'; \
	   echo 'extern const Module mm41_mod_core;'; \
	   for m in $(MODULES); do echo "extern const Module mm41_mod_$$m;"; done; \
	   echo 'const Module *const mm41_builtin_modules[] = {'; \
	   echo '  &mm41_mod_core,'; \
	   for m in $(MODULES); do echo "  &mm41_mod_$$m,"; done; \
	   echo '  NULL'; echo '};'; } > $@.tmp; \
	if [ ! -f "$@" ] || ! cmp -s "$@.tmp" "$@"; then mv "$@.tmp" "$@"; else rm -f "$@.tmp"; fi

$(OBJ_DIR)/module_table.o: $(MODULE_TABLE) $(GIT_HEADER)
	$(CC) $(CFLAGS) $(CPPFLAGS) $(DEPFLAGS) -c $< -o $@

# The tutorial, doc/tutor.txt, as a string in the binary (one literal per line).
$(OBJ_DIR)/tutor_text.c: doc/tutor.txt
	@$(MKDIR_P) "$(@D)"
	@{ echo '/* generated by make from doc/tutor.txt */'; \
	   echo 'const char mm41_tutor_text[] ='; \
	   sed -e 's/\\/\\\\/g' -e 's/"/\\"/g' -e 's/^/"/' -e 's/$$/\\n"/' doc/tutor.txt; \
	   echo ';'; } > $@

$(OBJ_DIR)/tutor_text.o: $(OBJ_DIR)/tutor_text.c
	$(CC) $(filter-out -Wpedantic,$(CFLAGS)) -Wno-overlength-strings -c $< -o $@

# The tax schedules, data/tax/NAME.txt, as strings in the binary: a table of
# { "NAME", text } pairs that the finance module searches (salary.c).
TAX_FILES := $(sort $(wildcard $(DATA_DIR)/tax/*.txt))
$(OBJ_DIR)/tax_text.c: $(TAX_FILES)
	@$(MKDIR_P) "$(@D)"
	@{ echo '/* generated by make from data/tax */'; \
	   echo 'const char *const mm41_tax_builtin[][2] = {'; \
	   for f in $(TAX_FILES); do \
	     printf '{ "%s",\n' "$$(basename "$$f" .txt)"; \
	     sed -e 's/\\/\\\\/g' -e 's/"/\\"/g' -e 's/^/"/' -e 's/$$/\\n"/' "$$f"; \
	     echo '},'; \
	   done; \
	   echo '{ 0, 0 } };'; } > $@

$(OBJ_DIR)/tax_text.o: $(OBJ_DIR)/tax_text.c
	$(CC) $(filter-out -Wpedantic,$(CFLAGS)) -Wno-overlength-strings -c $< -o $@

# Pull in auto-generated header dependencies (safe if missing)
-include $(DEPS)

# --- User-local install (default) ---
# Default installs release to avoid accidentally installing ASan builds.
install: MODE=release
install: $(TARGET)
	@echo "Installing $(APP) ($(MODE)) binary to $(DESTDIR)$(BINDIR)"
	$(INSTALL) -d "$(DESTDIR)$(BINDIR)" "$(DESTDIR)$(MANDIR)" "$(DESTDIR)$(DOCDIR)"
	$(INSTALL) -m 755 "$(TARGET)" "$(DESTDIR)$(BINDIR)/$(APP)"
	$(INSTALL) -m 644 mm41.1 "$(DESTDIR)$(MANDIR)/mm41.1"
	$(INSTALL) -m 644 $(DOCS) "$(DESTDIR)$(DOCDIR)/"
	@case ":$$PATH:" in *":$(BINDIR):"*) ;; *) echo "note: $(BINDIR) is not in your PATH" ;; esac

	@echo "Installing config to $(APP_CONF_DIR)"
	$(INSTALL) -d "$(APP_CONF_DIR)"
	@for f in $(CONFIG_SRC); do \
	  base=$$(basename "$$f"); \
	  if [ ! -f "$(APP_CONF_DIR)/$$base" ]; then \
	    echo "  -> $$base (new)"; \
	    $(INSTALL) -m 644 "$$f" "$(APP_CONF_DIR)/$$base"; \
	  else \
	    echo "  -> $$base exists; keeping user's copy"; \
	  fi; \
	done
	@echo "Installing word modules to $(APP_CONF_DIR)/modules (shipped modules are replaced)"
	$(INSTALL) -d "$(APP_CONF_DIR)/modules"
	@for f in $(WORD_MODULES); do \
	  echo "  -> modules/$$(basename "$$f")"; \
	  $(INSTALL) -m 644 "$$f" "$(APP_CONF_DIR)/modules/"; \
	done
	@echo "Installing holiday calendars to $(APP_CONF_DIR)/holidays (shipped files are replaced; your own are kept)"
	$(INSTALL) -d "$(APP_CONF_DIR)/holidays"
	@for f in $(HOLIDAY_FILES); do \
	  echo "  -> holidays/$$(basename "$$f")"; \
	  $(INSTALL) -m 644 "$$f" "$(APP_CONF_DIR)/holidays/"; \
	done
	@if [ -f "$(APP_CONF_DIR)/predefined_macros.txt" ]; then \
	  echo "  note: $(APP_CONF_DIR)/predefined_macros.txt is no longer read; its words are now modules/std.mm"; \
	fi

# --- System-wide install (optional): `make install-system` ---
install-system: PREFIX=/usr/local
install-system: BINDIR=$(PREFIX)/bin
install-system: install

uninstall:
	@echo "Removing $(DESTDIR)$(BINDIR)/$(APP), the man page and $(DESTDIR)$(DOCDIR)"
	@rm -f "$(DESTDIR)$(BINDIR)/$(APP)" "$(DESTDIR)$(MANDIR)/mm41.1"
	@rm -rf "$(DESTDIR)$(DOCDIR)"
	@echo "Left $(APP_CONF_DIR) in place (user data)."

# Regenerate the command reference from the dispatch table, and the plain-text
# manual that `manual` opens in the pager (needs pandoc; without it the
# committed doc/mm41-manual.txt is kept).
docs: $(TARGET)
	./$(TARGET) --commands > COMMANDS.md
	./$(TARGET) --commands-tex > doc/commands.tex
	@if command -v pandoc >/dev/null 2>&1; then \
	  echo "Rendering doc/mm41-manual.txt"; \
	  sed -e 's/\\begin{rpn}/\\begin{verbatim}/' -e 's/\\end{rpn}/\\end{verbatim}/' \
	      -e 's/^\\input{commands.tex}/The command reference is in COMMANDS.md and at the prompt: help <name>./' \
	      doc/manual.tex > doc/manual-text.tex; \
	  ( printf 'MM-41 USER MANUAL, version %s\n\n' "$$(sed -n 's/.*MM41_VERSION "\(.*\)".*/\1/p' include/globals.h)"; \
	    printf 'Type  manual <chapter or word>  at the prompt to open this file there; in the pager, n finds the next match, q returns.\n\n'; \
	    cd doc && pandoc -f latex -t plain --columns=88 --lua-filter=manual-text.lua manual-text.tex 2>/dev/null ) > doc/mm41-manual.txt.tmp; \
	  ( head -4 doc/mm41-manual.txt.tmp; echo "CONTENTS"; echo; grep -E '^[0-9]+(\.[0-9]+)?  ' doc/mm41-manual.txt.tmp | sed 's/^/  /'; echo; tail -n +5 doc/mm41-manual.txt.tmp ) > doc/mm41-manual.txt; \
	  rm -f doc/mm41-manual.txt.tmp doc/manual-text.tex; \
	else echo "pandoc not found: keeping doc/mm41-manual.txt as it is"; fi

# Build a compiled module as a shared object: make shared-module DIR=path/to/module
# (all .c files in DIR -> DIR/<basename>.so). Load it with "<path>.so" load, or
# drop it into $(APP_CONF_DIR)/modules/ to have it loaded at startup.
.PHONY: shared-module
shared-module:
	@test -n "$(DIR)" || { echo "usage: make shared-module DIR=path/to/module"; exit 2; }
	$(CC) -std=c17 -Wall -Wextra -O2 -fPIC -shared $(SHARED_LDFLAGS) -Iinclude -Ivendor/decNumber -DHAVE_STDBOOL_H=1 -DHAVE_STDINT_H=1 $(PLATFORM_CFLAGS) -o "$(DIR)/$$(basename "$(DIR)").so" $(DIR)/*.c -lm

# The user manual: doc/manual.tex + the generated command tables -> doc/mm41-manual.pdf.
# Needs LuaLaTeX (or XeLaTeX: LATEX=xelatex) with fontspec, booktabs, longtable, tcolorbox.
LATEX ?= lualatex
manual: docs
	cd doc && latexmk -$(LATEX) -interaction=nonstopmode -halt-on-error manual.tex
	cp doc/manual.pdf doc/mm41-manual.pdf
	cd doc && latexmk -c manual.tex >/dev/null 2>&1 || true

clean:
	rm -rf build bin

doc:
	doxygen Doxyfile
