#ifndef SPLASH_H
#define SPLASH_H

#include <time.h>

void splash_screen(void);
void splash_screen_at(const struct tm *when);   /* as it is drawn at that moment */

#endif //SPLASH_H
