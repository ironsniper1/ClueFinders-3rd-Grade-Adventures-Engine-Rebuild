#ifndef CF3_PNG_H
#define CF3_PNG_H
#include <stdint.h>
int png_write8(const char *path, int w, int h, const uint8_t *px, int pitch, const uint8_t pal[768]);
#endif
