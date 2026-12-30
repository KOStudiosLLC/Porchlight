#pragma once
// The top screen's photo window: 208x156 pixels at (24,24), where loadPhoto()
// (graphics.cpp) draws the user's photo and restoreBoxArtRectPixels()
// (ThemeTextures.cpp) puts it back behind box art.
//
// A skin's photo background (top_photo) leaves this window as an unpainted key
// colour - magenta 0xFC1F on the stock skin - for the photo to cover. Nothing
// may publish that key. photo_window_fill() writes the window of a 256-pixel
// wide RGB15 buffer exactly the way loadPhoto() fills the screen: opaque black
// padding, with the photo centred on it when the photo is usable. A missing,
// empty or oversized photo leaves the padding alone. Pixels outside the window
// are never touched.
//
// Plain C++ with no DS dependency, so the host test includes it as it is.

enum : unsigned {
	PhotoWindowX = 24,
	PhotoWindowY = 24,
	PhotoWindowWidth = 208,
	PhotoWindowHeight = 156,
	PhotoWindowStride = 256,
};
static const unsigned short PhotoWindowPadding = 0x8000;

// Some themes have no picture for objects apart from the one for photos: its window
// still holds the key where nothing stands in it. Those dots, and no others,
// become the padding.
inline void photo_window_clear_key(unsigned short *buffer, unsigned short key) {
	for (unsigned y = 0; y < PhotoWindowHeight; y++) {
		unsigned short *row = buffer + (PhotoWindowY + y) * PhotoWindowStride + PhotoWindowX;
		for (unsigned x = 0; x < PhotoWindowWidth; x++) if (row[x] == key) row[x] = PhotoWindowPadding;
	}
}

inline bool photo_window_usable(const unsigned short *photo, unsigned width, unsigned height) {
	return photo && width > 0 && height > 0 && width <= PhotoWindowWidth && height <= PhotoWindowHeight;
}

inline void photo_window_fill(unsigned short *buffer, const unsigned short *photo, unsigned width, unsigned height) {
	for (unsigned y = 0; y < PhotoWindowHeight; y++) {
		unsigned short *row = buffer + (PhotoWindowY + y) * PhotoWindowStride + PhotoWindowX;
		for (unsigned x = 0; x < PhotoWindowWidth; x++) row[x] = PhotoWindowPadding;
	}
	if (!photo_window_usable(photo, width, height)) return;
	const unsigned x0 = PhotoWindowX + (PhotoWindowWidth - width) / 2;
	const unsigned y0 = PhotoWindowY + (PhotoWindowHeight - height) / 2;
	for (unsigned y = 0; y < height; y++) {
		unsigned short *row = buffer + (y0 + y) * PhotoWindowStride + x0;
		const unsigned short *src = photo + y * width;
		for (unsigned x = 0; x < width; x++) row[x] = src[x];
	}
}
