#ifndef GOLF_SAVE_H
#define GOLF_SAVE_H

#include <stdbool.h>
#include "golf_core.h"

#define DEFAULT_SAVE_PATH "saves/duffer_course.duf"

bool golf_save_course(const GolfState *gs, const char *path);
bool golf_load_course(GolfState *gs, const char *path);
bool golf_save_exists(const char *path);

#endif /* GOLF_SAVE_H */
