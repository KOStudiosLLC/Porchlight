// The sprites' own type and the words that go with a sheet (draw2d.cpp draws them; nothing here does).
#pragma once
#include <nds.h>
typedef struct { int width, height, u_off, v_off, textureID; } glImage;
typedef enum { GL_RGB32_A3 = 1, GL_RGB4, GL_RGB16, GL_RGB256 } GL_TEXTURE_TYPE_ENUM;
typedef enum { TEXTURE_SIZE_8, TEXTURE_SIZE_16, TEXTURE_SIZE_32, TEXTURE_SIZE_64, TEXTURE_SIZE_128, TEXTURE_SIZE_256, TEXTURE_SIZE_512, TEXTURE_SIZE_1024 } GL_TEXTURE_SIZE_ENUM;
enum { TEXGEN_OFF = 0, GL_TEXTURE_COLOR0_TRANSPARENT = 1 << 29 };
