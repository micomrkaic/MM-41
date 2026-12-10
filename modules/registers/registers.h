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

#include <stdbool.h>

#ifndef REGISTERS_H
#define REGISTERS_H

typedef struct {
    stack_element value;
    bool occupied;
} Register;

#define MAX_REG 1000
extern Register registers[MAX_REG];  // the numbered registers, 0..999

/* Named registers: "rate" where a number would go. As many as are wanted;
   kept sorted by name. A name is a letter or _ and then letters, digits,
   _ and . (so that a group can share a prefix: loan.rate, loan.term). */
#define MAX_REG_NAME 32
typedef struct {
    char name[MAX_REG_NAME];
    stack_element value;
} NamedRegister;
extern NamedRegister *named_registers;
extern int named_register_count;
bool register_name_ok(const char *name);

stack_element copy_element(const stack_element* src);
void free_element(stack_element* el);
void store_to_register(Stack* stack);
void recall_from_register(Stack* stack);
void show_registers_status(void);
void init_registers(void);
void free_all_registers(void);
void load_registers_from_file(const char* filename);
void save_registers_to_file(const char* filename);
int  registers_write_file(const char* filename, const char *heading);   /* 0 on success */
int  registers_read_file(const char* filename);                         /* lines skipped, -1 if it cannot be opened */
int  view_registers(const char *prefix);                                 /* view regs, view regs loan. */
void clear_register(Stack *stack);                                      /* reg clreg */
int  edit_registers(void);                                              /* edit regs */
void find_first_free_register(Stack *stack);
#endif //REGISTERS_H

