// The colour the Settings find for a theme that has just been chosen, from its background files alone (common/pictureFile.h,
// pictureGround.h). Prints "file colour" for each file given; without one: the built-in theme's own three, which
// settings/arm9/source/themeGround.cpp carries as numbers.
#include <assert.h>
#include <stdio.h>
#include <fstream>
#include <iterator>
#include <string>
#include "common/pictureFile.h"
#include "common/pictureGround.h"
static uint16_t of(const std::string &path) {
	std::ifstream f(path, std::ios::binary);
	const std::vector<char> all((std::istreambuf_iterator<char>(f)), {});
	static uint16_t picture[PictureFile::Dots];
	if (!PictureFile::read((const uint8_t *)all.data(), all.size(), picture, nullptr)) return 0;
	for (size_t cut : {all.size() / 2, size_t(70), size_t(20)})   // a file cut short is refused or read, and never past its end
		if (cut < all.size()) { static uint16_t other[PictureFile::Dots]; const std::vector<uint8_t> part(all.begin(), all.begin() + cut); PictureFile::read(part.data(), cut, other, nullptr); }
	return pictureGround(picture, 0x7C1F);
}
int main(int n, char **a) {
	for (int i = 1; i < n; ++i) printf("%s\t%04X\n", a[i], of(a[i]));
	if (n > 1) return 0;
	const std::string white = "romsel_dsimenutheme/nitrofiles/themes/dsi/white/background/";
	std::ifstream f("settings/arm9/source/themeGround.cpp");
	const std::string code((std::istreambuf_iterator<char>(f)), {});
	char line[96];
	snprintf(line, sizeof line, "InnerTop = 0x%04X, InnerTopPhoto = 0x%04X, InnerBottom = 0x%04X;", of(white + "top.grf"), of(white + "top_photo.grf"), of(white + "bottom.grf"));
	puts(line);
	assert(code.find(line) != std::string::npos);
}
