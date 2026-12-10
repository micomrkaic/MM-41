#ifndef TAB_COMPLETION_H
#define TAB_COMPLETION_H

char* function_name_generator(const char* text, int state);
char** function_name_completion(const char* text, int start, int end);

/* Names to offer inside quotes ("ra<TAB>): the i-th, NULL past the last. The
   registers module sets it to its named registers; without one, or with no
   match, readline completes a file name there as before. */
extern const char *(*completion_quoted_name)(int i);

#endif // TAB_COMPLETION_H
