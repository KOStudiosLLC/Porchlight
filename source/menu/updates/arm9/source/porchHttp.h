#pragma once
// porchHttp.h - an update out of a plain web page, in pieces. What it asks, word for word:
//     GET /latest HTTP/1.1                       GET /porchlight-0.2.update HTTP/1.1
//     Host: <the page>                           Host: <the page>
//                                                Range: bytes=84424-150123
// and nothing more: no number of the console, no name, no version it has, no cookie. It follows no redirection and trusts nothing that comes: whether
// it is genuine is decided by porchUpdate.h alone. A line that breaks is dialled again; after five times in a row without a byte it gives up.
#include "porchUpdate.h"

namespace PorchUpdate {

// One connection. The DSi's sockets, or the desk's.
struct Line {
	virtual ~Line() {}
	virtual bool dial(void) = 0;                            // begins; false: cannot
	virtual int up(void) = 0;                               // 1: it stands. 0: not yet. -1: it will not
	virtual int send(const char *text, int size) = 0;       // all of it, or -1
	virtual int recv(uint8_t *to, int size) = 0;            // more than 0: so many. 0: nothing yet. -1: over
	virtual void hang(void) = 0;
	virtual uint32_t ms(void) = 0;                          // a clock that goes on
};

class HttpSource : public Source {
	static constexpr uint32_t kSkip = 16 * 1024;
	enum Now : uint8_t { Down, Dialling, Asked, Body };
	Line &line; const char *host; const uint32_t quiet; char name[40] = "";
	Now now = Down;
	bool forHead = false, keep = false;
	uint32_t at = 0, end = 0;                                // of the answer that is coming: the next byte, and one past its last
	uint32_t since = 0, wait = 0; unsigned failed = 0;
	char head_[1200]; unsigned headHas = 0;
	uint8_t left[512]; unsigned leftAt = 0, leftHas = 0;    // came along with the head of the answer
	uint32_t questions_ = 0;

	bool drop(void) {                                       // false: that was the last try
		line.hang(); now = Down; leftHas = leftAt = 0; since = line.ms();
		static const uint16_t pause[] = {0, 500, 1000, 2000, 4000};
		if (failed >= sizeof pause / sizeof *pause) { failed = 0; return false; }
		wait = pause[failed++];
		return true;
	}
	bool ask(uint32_t from, uint32_t to) {
		char q[200];
		int n = snprintf(q, sizeof q, "GET /%s HTTP/1.1\r\nHost: %s\r\n", forHead ? "latest" : name, host);
		if (!forHead) n += snprintf(q + n, sizeof q - (unsigned)n, "Range: bytes=%lu-%lu\r\n", (unsigned long)from, (unsigned long)(to - 1));
		n += snprintf(q + n, sizeof q - (unsigned)n, "\r\n");
		if (n >= (int)sizeof q || line.send(q, n) != n) return false;
		at = from; end = to; headHas = 0; leftAt = leftHas = 0; now = Asked; since = line.ms(); questions_++;
		return true;
	}
	static const char *field(const char *h, const char *key) {      // value of a line of the answer's head; keys in small letters
		for (const char *l = strstr(h, "\r\n"); l; l = strstr(l, "\r\n")) {
			l += 2; const char *k = key;
			while (*k && (*l | (*l >= 'A' && *l <= 'Z' ? 32 : 0)) == *k) l++, k++;
			if (!*k && *l == ':') { do l++; while (*l == ' '); return l; }
		}
		return nullptr;
	}
	// The head of an answer. 1: right, the bytes follow. 0: not all there. -1: not what was asked for.
	int answer(void) {
		uint8_t b[256]; const int n = line.recv(b, sizeof b);
		if (n < 0) return -2;
		if (!n) return 0;
		since = line.ms();
		for (int i = 0; i < n; i++) {
			if (headHas >= sizeof head_ - 1) return -1;
			head_[headHas++] = (char)b[i];
			if (headHas < 4 || memcmp(head_ + headHas - 4, "\r\n\r\n", 4)) continue;
			head_[headHas] = 0;
			leftHas = (unsigned)(n - i - 1); leftAt = 0; memcpy(left, b + i + 1, leftHas);
			if (strncmp(head_, "HTTP/1.", 7) || field(head_, "transfer-encoding") || field(head_, "content-encoding")) return -1;
			const int code = atoi(head_ + 9);
			const char *size = field(head_, "content-length"), *range = field(head_, "content-range"), *over = field(head_, "connection");
			keep = head_[7] == '1' && !(over && (*over | 32) == 'c');
			if (!size) return -1;
			const uint32_t bytes = (uint32_t)strtoul(size, nullptr, 10);
			if (forHead) return code == 200 && bytes == kHeadBytes ? 1 : -1;
			if (code != 206 || !range || strncmp(range, "bytes ", 6)) return -1;            // also: a server that knows no ranges
			char *dash; const uint32_t a = (uint32_t)strtoul(range + 6, &dash, 10), z = *dash == '-' ? (uint32_t)strtoul(dash + 1, nullptr, 10) : 0;
			return a == at && z + 1 == end && bytes == end - at ? 1 : -1;
		}
		return 0;
	}
	int body(uint8_t *to, uint32_t size) {
		if (size > end - at) size = end - at;
		int n;
		if (leftAt < leftHas) { n = (int)(leftHas - leftAt < size ? leftHas - leftAt : size); memcpy(to, left + leftAt, (size_t)n); leftAt += (unsigned)n; }
		else n = line.recv(to, (int)size);
		if (n > 0) { at += (uint32_t)n; since = line.ms(); failed = 0; }
		return n;
	}
	int get(bool head, uint32_t from, uint8_t *to, uint32_t size, uint32_t until) {
		if (now != Down && line.ms() - since > quiet) return drop() ? 0 : -1;
		switch (now) {
		case Down:
			if (line.ms() - since < wait) return 0;
			since = line.ms();
			if (!line.dial()) return drop() ? 0 : -1;
			now = Dialling; at = end = 0;
			return 0;
		case Dialling: {
			const int s = line.up();
			if (!s) return 0;
			forHead = head;
			return s > 0 && ask(from, until) ? 0 : drop() ? 0 : -1;
		}
		case Asked: {
			const int a = answer();
			if (a == 1) now = Body;
			else if (a == -1) { line.hang(); now = Down; wait = 0; since = line.ms(); return -1; }  // an answer, but no: asking again does not help
			else if (a == -2) return drop() ? 0 : -1;
			return 0;
		}
		case Body:
			if (head == forHead && from != at && from > at && from < end && from - at <= kSkip) {   // a small piece in between that the card has
				uint8_t b[512]; const uint32_t n = from - at < sizeof b ? from - at : sizeof b;
				return body(b, n) < 0 ? (drop() ? 0 : -1) : 0;
			}
			if (head != forHead || from != at || at == end) {
				if (at != end || !keep) { line.hang(); now = Down; wait = 0; since = line.ms() - 1; return 0; }
				forHead = head;
				return ask(from, until) || drop() ? 0 : -1;
			}
			const int n = body(to, size);
			return n < 0 ? (drop() ? 0 : -1) : n;
		}
		return -1;
	}
public:
	HttpSource(Line &l, const char *page, uint32_t quietMs = 15000) : line(l), host(page), quiet(quietMs) {}
	~HttpSource() override { line.hang(); }
	HttpSource(const HttpSource &) = delete;
	HttpSource &operator=(const HttpSource &) = delete;
	int head(uint8_t *to, uint32_t from, uint32_t size) override {
		return get(true, from, to, size, kHeadBytes);
	}
	int read(uint32_t from, uint8_t *to, uint32_t size, uint32_t until) override { return name[0] ? get(false, from, to, size, until) : -1; }
	// Which update: from the head, which is signed; all the same only letters, digits, points and dashes come into a question.
	bool known(const Head &h) override {
		for (const char *c = h.version; *c; c++) if (!((*c >= '0' && *c <= '9') || ((*c | 32) >= 'a' && (*c | 32) <= 'z') || *c == '.' || *c == '-')) return false;
		return snprintf(name, sizeof name, "porchlight-%s.update", h.version) < (int)sizeof name;
	}
	// The line is given up: by a key, by a radio that went away, at the end. Whoever asks again dials anew, at once and with all its tries.
	void hang(void) { line.hang(); now = Down; leftHas = leftAt = 0; failed = 0; wait = 0; since = line.ms(); }
	uint32_t questions(void) const { return questions_; }
};
} // namespace PorchUpdate
