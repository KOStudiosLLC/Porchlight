#pragma once
// A theme's copy on its way to the card, a step at a time, whole or not there at whichever step the power goes. It gets its length
// and an empty first sector before anything else, then everything but that sector; the first one, which says what the copy is and
// how long (ThemePack::PackedHeader), is the last thing written, when all the others lie on the card. Nobody takes a file
// without it (ThemePack::peek). It has its own name from the beginning: a new name in place of another would be one more moment
// at which the card can be left with two names for one file.
// Plain stdio: tools/host-tests/theme_copy_cut_test.py cuts the power at every sector.
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
#include <algorithm>
#include <string>
#include <utility>
#include "common/firmFile.h"

class ThemeCopyFile {
public:
	enum class Is : uint8_t { Works, There, Refused };    // Refused: no room, or no card. Nothing of it stays
	static constexpr uint32_t Head = 512;

	bool on() const { return at_ != At::Off; }
	// inPage: cardRunInPage(), for pieces that go straight to the card.
	void begin(std::string name, const uint8_t *data, uint32_t bytes, uint32_t inPage = 0) { name_ = std::move(name); data_ = data; bytes_ = bytes; inPage_ = inPage; done_ = std::min(Head, bytes); at_ = At::Lay; }
	Is step(uint32_t piece)
	{
		static const uint8_t nothing[Head] = {};
		switch (at_) {
		case At::Lay:
			f_ = fopen(name_.c_str(), "wb");
			return goes(f_, At::Long);
		case At::Long: {
			FILE *const f = f_;
			bool ok = ftruncate(fileno(f), bytes_) == 0 && fseek(f, 0, SEEK_END) == 0 && ftell(f) == (long)bytes_;   // a full card gives less, and says nothing
			ok = ok && fseek(f, 0, SEEK_SET) == 0 && fwrite(nothing, 1, done_, f) == done_;
			firmFile(f, name_.c_str());               // in this step: from here on anybody may close it
			return goes(ok, At::Laid);
		}
		case At::Laid: {
			FILE *const f = std::exchange(f_, nullptr);
			return goes(fclose(f) == 0, At::Open);
		}
		case At::Open:
			f_ = fopen(name_.c_str(), "r+b");
			return goes(f_ && setvbuf(f_, NULL, _IONBF, 0) == 0 && fseek(f_, done_, SEEK_SET) == 0, done_ < bytes_ ? At::Body : At::Shut);
		case At::Body: {
			const uint32_t n = std::min(piece - (done_ + inPage_) % piece, bytes_ - done_);
			const bool ok = fwrite(data_ + done_, 1, n, f_) == n;
			done_ += n;
			return goes(ok, done_ < bytes_ ? At::Body : At::Shut);
		}
		case At::Shut: {
			FILE *const f = std::exchange(f_, nullptr);
			return goes(fclose(f) == 0, At::First);
		}
		case At::First: {
			FILE *const f = fopen(name_.c_str(), "r+b");
			const uint32_t n = std::min(Head, bytes_);
			bool ok = f && setvbuf(f, NULL, _IONBF, 0) == 0 && fwrite(data_, 1, n, f) == n;
			if (f) ok = fclose(f) == 0 && ok;
			return goes(ok, At::Off);
		}
		default: return Is::Refused;
		}
	}
	bool opens() const { return at_ == At::Lay || at_ == At::Open || at_ == At::First; }   // the next step goes by the name
	int does() const { return (int)at_; }                 // for the notes of a test build
	// Nobody waits for it any more. What there is stays, and is no copy. The open file, for whoever may use the card.
	FILE *leave() { at_ = At::Off; return std::exchange(f_, nullptr); }

private:
	enum class At : uint8_t { Off, Lay, Long, Laid, Open, Body, Shut, First };
	Is goes(bool ok, At next)
	{
		if (ok) { at_ = next; return next == At::Off ? Is::There : Is::Works; }
		if (FILE *const f = leave()) fclose(f);
		remove(name_.c_str());                           // the room is somebody else's
		return Is::Refused;
	}
	std::string name_;
	const uint8_t *data_ = nullptr;
	uint32_t bytes_ = 0, done_ = 0, inPage_ = 0;
	FILE *f_ = nullptr;
	At at_ = At::Off;
};
