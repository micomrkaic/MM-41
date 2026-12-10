/*
 * This file is part of MM-41
 *
 * MM-41 is free software: you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option) any later
 * version. See <https://www.gnu.org/licenses/>.
 */

#include "module.h"
#include "errors.h"
#include "stack.h"
#include "registers.h"
#include "tab_completion.h"
#include "globals.h"

static const char *named_at(int i) { return i >= 0 && i < named_register_count ? named_registers[i].name : NULL; }
static int registers_init(void) { init_registers(); completion_quoted_name = named_at; return 0; }
static void registers_shutdown(void) { free_all_registers(); }

static int op_sto(Stack *stack) { (void)stack; (void)(store_to_register(stack)); return 0; }
static int op_rcl(Stack *stack) { (void)stack; (void)(recall_from_register(stack)); return 0; }
static int op_ffr(Stack *stack) { (void)stack; (void)(find_first_free_register(stack)); return 0; }
static int op_pr(Stack *stack) { (void)stack; (void)(show_registers_status()); return 0; }
static int op_saveregs(Stack *stack) { (void)stack; (void)(save_registers_to_file(REGISTERS_PATH)); return 0; }
static int op_loadregs(Stack *stack) { (void)stack; (void)(load_registers_from_file(REGISTERS_PATH)); return 0; }
static int op_viewregs(Stack *stack) { (void)stack; skip_stack_printing = true; return view_registers(NULL); }
static int op_viewgroup(Stack *stack) {
  char *prefix;
  if (pop_string_arg(stack, "viewgroup", &prefix) != 0) return -1;
  skip_stack_printing = true;
  int rc = view_registers(prefix);
  free(prefix);
  return rc;
}
static int op_clreg(Stack *stack) { clear_register(stack); return 0; }
static int op_editregs(Stack *stack) { (void)stack; skip_stack_printing = true; return edit_registers(); }
static int op_clregs(Stack *stack) { (void)stack; (void)(free_all_registers()); return 0; }

static const Op table[] = {
  { "sto", 2, op_sto, "Registers", "x reg --", "store x in a register: reg is a number, 0 to 999, or a name in quotes (2.5 \"rate\" sto); any type of x. A name is a letter, then letters, digits, _ and ., so a group can share a prefix (loan.rate, loan.term)", "42 0 sto" },
  { "rcl", 1, op_rcl, "Registers", "reg -- x", "push a copy of a register, by number or by name (\"rate\" rcl)", "0 rcl" },
  { "clreg", 1, op_clreg, "Registers", "reg --", "empty one register, by number or by name (clregs empties them all)", "0 clreg" },
  { "viewgroup", 1, op_viewgroup, "Registers", "\"prefix\" --", "the named registers whose names begin with prefix, as a table (at the prompt: view regs loan.)", "\"loan.\" viewgroup" },
  { "ffr", 0, op_ffr, "Registers", "-- n", "number of the first free numbered register", "ffr" },
  { "pr", 0, op_pr, "Registers", "--", "which registers are in use: the numbers, as ranges, and the names (view regs shows the values too)", "pr" },
  { "viewregs", 0, op_viewregs, "Registers", "--", "the registers in use, numbered and named, as a table: number or name, type and value, through the pager when there are many (at the prompt: view regs). A long value is cut; reg rcl view shows a matrix in full", "viewregs" },
  { "editregs", 0, op_editregs, "Registers", "--", "the registers in your editor ($VISUAL, $EDITOR), one per line in the form saveregs writes; saving and quitting stores them, deleting a line clears a register (at the prompt: edit regs). A text that cannot be read back changes nothing and is kept", "editregs" },
  { "saveregs", 0, op_saveregs, "Registers", "--", "save all registers, numbered and named, to registers.txt in the config directory", "saveregs" },
  { "loadregs", 0, op_loadregs, "Registers", "--", "load the registers saved by saveregs", "loadregs" },
  { "clregs", 0, op_clregs, "Registers", "--", "clear all registers, numbered and named (reg clreg clears one)", "clregs" },
};

const Module mm41_mod_registers = {
  "registers", "1.2", "1000 numbered registers and any number of named ones, of any type; a table view, editing in your editor",
  table, (int)(sizeof table / sizeof table[0]), registers_init, registers_shutdown, 0
};
