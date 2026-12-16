#ifndef PD_TYPE_H
#define PD_TYPE_H
#include "draw.h"

enum { LEFT, CENTER, RIGHT, BOLD = 4, ITALIC = 8 };
float text_width(const char *str, float h);
void label(float x, float y, float h, const char *str, Color color, int style);
void sign_text(Point base, float height, const char *str, Color ink, Color color);
void wordmark(float x, float y, float w);

#endif
