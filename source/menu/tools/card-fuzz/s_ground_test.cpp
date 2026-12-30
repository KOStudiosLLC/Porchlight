// The colour Settings takes from a theme's backgrounds (common/pictureFile.h, common/pictureGround.h).
// sources: universal/source/lodepng/lodepng.cpp
// include: universal/include
#include "card.h"
#include "pictures.h"
#include <memory>
#include "common/pictureFile.h"
#include "common/pictureGround.h"
const unsigned headerBytes = 60;
void seeds(const Add &add) {
	using namespace Pictures;
	add(grf(256, 192, false)); add(grf(256, 192, true)); add(png(256, 192)); add(bmp16(256, 192)); add(bmp4(256, 192)); add(bmp4(256, 192).substr(0, 5000)); add(png(256, 192).substr(0, 900));
}
void one(const uint8_t *data, size_t size) {
	std::unique_ptr<uint8_t[]> file(new uint8_t[size]);
	if (size) memcpy(file.get(), data, size);
	std::unique_ptr<uint16_t[]> table(new uint16_t[0x8000]), picture(new uint16_t[PictureFile::Dots]);
	for (int i = 0; i < 0x8000; ++i) table[i] = i;
	for (const uint16_t *colours : {(const uint16_t *)nullptr, (const uint16_t *)table.get()})
		if (PictureFile::read(file.get(), size, picture.get(), colours)) { Card::touch(picture.get(), PictureFile::Dots * 2); pictureGround(picture.get(), 0x7C1F); }
}
