#include "gif.hpp"
#include "myDSiMode.h"
#include "common/twlmenusettings.h"
#include "common/tonccpy.h"
#include "lzw.hpp"

#include <algorithm>
#include <stdio.h>
#include <stdlib.h>

extern u16* colorTable;

// A file that is cut off ends here: 0 is also the end of every list of blocks
static u8 next(FILE *file) {
	const int c = fgetc(file);
	return c == EOF ? 0 : c;
}

// Is there room for this much more, and some left for the rest of the program
static bool room(size_t bytes) {
	void *volatile p = malloc(bytes + 0x20000);   // volatile: asked for and given back is else left out
	free(p);
	return p;
}

std::vector<Gif *> Gif::_animating;
const volatile u32 *Gif::giveUp;

void Gif::timerHandler(void) {
	for (auto gif : _animating) {
		gif->displayFrame();
	}
}

void Gif::displayFrame(void) {
	if (_frames.empty() || _paused || ++_currentDelayProgress < _currentDelay)
		return;

	_currentDelayProgress = 0;
	_waitingForInput = false;

	if (_currentFrame >= _frames.size()) {
		_currentFrame = 0;
		_currentLoop++;
	}

	if (_currentLoop > _loopCount) {
		_finished = true;
		_paused = true;
		_currentLoop = 0;
		return;
	}

	Frame &frame = _frames[_currentFrame++];

	if (frame.hasGCE) {
		_currentDelay = frame.gce.delay;
		if (frame.gce.delay == 0) {
			_finished = true;
			_paused = true;
		} else if (frame.gce.userInputFlag) {
			_waitingForInput = true;
		}
	}

	std::vector<u16> &gifColorTable = frame.descriptor.lctFlag ? frame.lct : _gct;
	u16* bgPalette = _top ? BG_PALETTE : BG_PALETTE_SUB;

	tonccpy(bgPalette, gifColorTable.data(), gifColorTable.size() * 2);

	// Disposal method 2 = fill with bg color
	if (frame.gce.disposalMethod == 2)
		toncset(_top ? BG_GFX : BG_GFX_SUB, header.bgColor, 256 * 192);

	// What of the picture lies on the screen
	const int width = frame.descriptor.w, height = frame.descriptor.h;
	const int left = frame.descriptor.x + (256 - header.width) / 2, above = frame.descriptor.y + (192 - header.height) / 2;
	const int from = std::max(0, -left), to = std::min(width, 256 - left);
	if (from >= to)
		return;
	u8 row[256];

	if (frame.image.compressed) { // Was left compressed to be able to fit
		int x = 0, y = 0;
		u8 *dst = (u8*)(_top ? BG_GFX : BG_GFX_SUB) + above * 256 + left;
		auto flush_fn = [&](std::vector<u8>::const_iterator begin, std::vector<u8>::const_iterator end) {
			for (; begin != end && y < height; ++begin) {
				const bool shown = x >= from && x < to && above + y >= 0 && above + y < 192;
				if (shown) {
					if (!frame.gce.transparentColorFlag || *begin != frame.gce.transparentColor)
						row[x - from] = *begin;
					else
						row[x - from] = *(dst + x);
				}
				x++;
				if (x >= width) {
					if (above + y >= 0 && above + y < 192)
						tonccpy(dst + from, row, to - from);
					y++;
					x = 0;
					dst += 256;
				}
			}
		};

		LZWReader reader(frame.image.lzwMinimumCodeSize, flush_fn);
		reader.decode(frame.image.imageData.begin(), frame.image.imageData.end());
	} else { // Already decompressed, just copy
		for (int y = std::max(0, -above); y < height && above + y < 192; y++) {
			const u8 *it = frame.image.imageData.data() + y * width + from;
			u8 *dst = (u8*)(_top ? BG_GFX : BG_GFX_SUB) + (above + y) * 256 + left + from;
			for (int x = 0; x < to - from; x++, it++) {
				if (!frame.gce.transparentColorFlag || *it != frame.gce.transparentColor)
					row[x] = *it;
				else
					row[x] = *(dst + x);
			}
			tonccpy(dst, row, to - from);
		}
	}
}

bool Gif::load(const char *path, bool top, bool animate) {
	_top = top;

	FILE *file = fopen(path, "rb");
	if (!file)
		return false;

	fseek(file, 0, SEEK_END);
	const bool compressed = ftell(file) > (dsiFeatures() ? 1 << 20 : 1 << 18); // Decompress files bigger than 1MiB (256KiB in DS Mode) while drawing
	fseek(file, 0, SEEK_SET);

	// Reserve space for 2,000 frames
	_frames.reserve(2000);

	// Read header
	const bool whole = fread(&header, sizeof(header), 1, file) == 1;

	// Check that this is a GIF
	if (!whole || (memcmp(header.signature, "GIF87a", sizeof(header.signature)) != 0 && memcmp(header.signature, "GIF89a", sizeof(header.signature)) != 0)) {
		fclose(file);
		return false;
	}

	// Load global color table
	if (header.gctFlag) {
		int numColors = (2 << header.gctSize);

		_gct = std::vector<u16>(numColors);
		for (int i = 0; i < numColors; i++) {
			const u8 r = fgetc(file);
			const u8 g = fgetc(file);
			const u8 b = fgetc(file);

			const u16 green = (g >> 2) << 5;
			_gct[i] = r >> 3 | (b >> 3) << 10;
			if (green & BIT(5)) {
				_gct[i] |= BIT(15);
			}
			for (int gBit = 6; gBit <= 10; gBit++) {
				if (green & BIT(gBit)) {
					_gct[i] |= BIT(gBit-1);
				}
			}
			if (colorTable) {
				_gct[i] = colorTable[_gct[i] % 0x8000];
			}
		}
	}

	// Set default loop count to 0, uninitialized default is 0xFFFF so it's infinite
	_loopCount = 0;

	Frame frame = Frame();
	while (1) {
		switch (fgetc(file)) {
			case 0x21: { // Extension
				switch (fgetc(file)) {
					case 0xF9: { // Graphics Control
						frame.hasGCE = true;
						const u8 size = next(file), known = std::min<u8>(size, sizeof(frame.gce));
						fread(&frame.gce, 1, known, file);
						fseek(file, size - known, SEEK_CUR);
						if (frame.gce.delay < 2) // If delay is less then 2, change it to 10
							frame.gce.delay = 10;
						fgetc(file); // Terminator
						break;
					} case 0x01: { // Plain text
						// Unsupported for now, I can't even find a text GIF to test with
						// frame.hasText = true;
						// fread(&frame.textDescriptor, 1, sizeof(frame.textDescriptor), file);
						fseek(file, 12, SEEK_CUR);
						while (u8 size = next(file)) {
							// char temp[size + 1];
							// fread(temp, 1, size, file);
							// frame.text += temp;
							fseek(file, size, SEEK_CUR);
						}
						// _frames.push_back(frame);
						// frame = Frame();
						break;
					} case 0xFF: { // Application extension
						if (fgetc(file) == 0xB) {
							char buffer[0xC] = {0};
							fread(buffer, 1, 0xB, file);
							if (strcmp(buffer, "NETSCAPE2.0") == 0) { // Check for Netscape loop count
								fseek(file, 2, SEEK_CUR);
								fread(&_loopCount, 1, sizeof(_loopCount), file);
								if (_loopCount == 0) // If loop count 0 is specified, loop forever
									_loopCount = 0xFFFF;
								fgetc(file); //terminator
								break;
							}
						}
					} case 0xFE: { // Comment
						// Skip comments and unsupported application extionsions
						while (u8 size = next(file)) {
							fseek(file, size, SEEK_CUR);
						}
						break;
					}
				}
				break;
			} case 0x2C: { // Image desriptor
				frame.hasImage = true;
				if (fread(&frame.descriptor, sizeof(frame.descriptor), 1, file) != 1)
					goto breakWhile;
				if (frame.descriptor.lctFlag) {
					int numColors = 2 << frame.descriptor.lctSize;
					frame.lct = std::vector<u16>(numColors);
					for (int i = 0; i < numColors; i++) {
						const u8 r = fgetc(file);
						const u8 g = fgetc(file);
						const u8 b = fgetc(file);

						const u16 green = (g >> 2) << 5;
						frame.lct[i] = r >> 3 | (b >> 3) << 10;
						if (green & BIT(5)) {
							frame.lct[i] |= BIT(15);
						}
						for (int gBit = 6; gBit <= 10; gBit++) {
							if (green & BIT(gBit)) {
								frame.lct[i] |= BIT(gBit-1);
							}
						}
						if (colorTable) {
							frame.lct[i] = colorTable[frame.lct[i] % 0x8000];
						}
					}
				}

				frame.image.lzwMinimumCodeSize = next(file);
				if (frame.image.lzwMinimumCodeSize < 1 || frame.image.lzwMinimumCodeSize > 8)
					goto breakWhile;
				const size_t pixels = (size_t)frame.descriptor.w * frame.descriptor.h;
				frame.image.compressed = compressed || pixels > 0x100000 || !room(pixels);
				std::vector<u8> &data = frame.image.imageData;
				if (frame.image.compressed) { // Leave compressed to fit more in RAM
					while (u8 size = next(file)) {
						const size_t end = data.size();
						if (end + size > data.capacity()) {
							if (!room(2 * end + size)) // What is there so far is shown
								goto breakWhile;
							data.reserve(2 * end + size);
						}
						data.resize(end + size);
						fread(data.data() + end, 1, size, file);
					}
				} else { // Decompress now for faster draw
					data = std::vector<u8>(pixels);
					size_t at = 0;
					auto flush_fn = [&at, &data](std::vector<u8>::const_iterator begin, std::vector<u8>::const_iterator end) {
						const size_t count = std::min<size_t>(end - begin, data.size() - at);
						std::copy(begin, begin + count, data.begin() + at);
						at += count;
					};
					LZWReader reader(frame.image.lzwMinimumCodeSize, flush_fn);

					while (u8 size = next(file)) {
						std::vector<u8> buffer(size);
						fread(buffer.data(), 1, size, file);
						reader.decode(buffer.begin(), buffer.end());
					}
				}
				if (_frames.size() == _frames.capacity() && !room(2 * sizeof(Frame) * _frames.size()))
					goto breakWhile;

				_frames.push_back(std::move(frame));
				frame = Frame();
				if (giveUp && *giveUp) goto breakWhile;
				break;
			} case EOF: // Cut off: what was whole is shown
			case 0x3B: { // Trailer
				goto breakWhile;
			}
		}
	}
	breakWhile:

	fclose(file);

	if (_frames.empty()) {
		_loopCount = 0xFFFF;
		return false;
	}

	_paused = false;
	_finished = loopForever();
	_frames.shrink_to_fit();
	if (animate)
		_animating.push_back(this);

	return true;
}
