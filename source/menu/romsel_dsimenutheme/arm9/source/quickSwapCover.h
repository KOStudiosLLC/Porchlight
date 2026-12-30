// A GAME WHOSE PICTURE TELLS NOBODY WHICH ONE IT IS (one colour or nearly: home_hop.h HOP_PICTURES +55, bit 3), or that has none (Game::none; the held one's, where Home was opened
// without its photo), and the one that waits to start: its cover fills the picture from edge to edge, else its icon on the icon's own colours. Only while the choice is up: the
// row's covers come through the same reader (coverLoad.h).
int coverDue = -1, coverReads = -1; bool topMade;       // the one that is wanted first; the one that is being read; all->top holds what was made here, not the game's own
FILE *scanFile; int scanRow, scanFrom;                  // the large cover (gameCover.cpp), a stretch of rows at a time; what of its width is the white strip at the left
constexpr int ScanW = 768, ScanH = 680, ScanStep = 12;
QS_STAYS const char *pathOf(int id) { return id == New ? newPath.c_str() : all->games[id].path; }
void artStands(int id) {                                // all->top is full
    all->top.have = WholeDots * 2; all->top.none = false; topMade = all->top.ready = true;
    if (id != New) if (Game &g = all->games[id]; !g.has) { smaller(all->top.dots, g.small); g.has = true; }
}
void artBegins(int id) { all->top.file.close(); all->top.ready = topMade = false; all->top.id = id; }
// From a cover of W x H dots, from its column x0 on, as much as is 4:3, nearly from the top. dot: at a place in sixteenths.
template <class F> void artFills(int id, int W, int H, int x0, F dot) {
    artBegins(id); int w = W - x0, h = w * 3 / 4; if (h > H) h = H, w = H * 4 / 3, x0 += (W - x0 - w) / 2; const int y0 = (H - h) / 12;
    for (int y = 0; y < 192; ++y) for (int x = 0; x < 256; ++x) all->top.dots[y * 256 + x] = dot(x0 * 16 + (2 * x + 1) * w * 8 / 256 - 8, y0 * 16 + (2 * y + 1) * h * 8 / 192 - 8);
    artStands(id);
}
// A box for this console has a white strip at its left with the console's name in it: nothing of the picture. light(x, y): a dot of the cover there, of 256 across and down.
template <class F> int stripOf(F light) {
    int white = 0, all_ = 0; for (int y = 100; y < 250; y += 6) for (int x = 6; x < 24; x += 3, ++all_) { const u32 c = light(x, y); const int r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31, most = std::max(r, std::max(g, b)), least = std::min(r, std::min(g, b)); white += least > 22 && most - least < 5; }
    return white * 10 > all_ * 7 ? 26 : 0;              // of 128 across
}
void iconStands(int id) {
    struct { u8 dots[512]; u16 colours[16]; } b = {}; u32 at = 0;
    if (FILE *f = fopen(pathOf(id), "rb")) { if (fseek(f, 0x68, SEEK_SET) || fread(&at, 1, 4, f) != 4 || !at || fseek(f, at + 0x20, SEEK_SET) || fread(&b, 1, sizeof(b), f) != sizeof(b)) b = {}; fclose(f); }
    const auto icon = [&](int x, int y) -> u16 { const int v = b.dots[((y >> 3) * 4 + (x >> 3)) * 32 + (y & 7) * 4 + ((x & 7) >> 1)], c = x & 1 ? v >> 4 : v & 15; return c ? b.colours[c] | 0x8000 : 0; };
    int own[3] = {}, n = 0, soft[4][4][3]; for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) if (const u16 c = icon(x, y)) { ++n; for (int k = 0; k < 3; ++k) own[k] += c >> 5 * k & 31; }
    for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) {      // its colours, a sixteenth of it each, a little deeper than they are, so that it stands out
        int sum[3] = {}, m = 0; for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) if (const u16 c = icon(i * 8 + x, j * 8 + y)) { ++m; for (int k = 0; k < 3; ++k) sum[k] += c >> 5 * k & 31; }
        for (int k = 0; k < 3; ++k) { const int all_ = n ? own[k] * 256 / n : 12 * 256; soft[j][i][k] = (m ? (sum[k] * 256 / m * 2 + all_ * 3) / 5 : all_) * 3 / 4; }
    }
    artBegins(id); u16 *const to = all->top.dots;
    for (int y = 0; y < 192; ++y) for (int x = 0; x < 256; ++x) {
        const int u = x * 3 * 16 / 255, v = y * 3 * 16 / 191, i = std::min(2, u >> 4), j = std::min(2, v >> 4), fu = u - i * 16, fv = v - j * 16; u16 c = 0x8000;
        for (int k = 0; k < 3; ++k) c |= ((soft[j][i][k] * (16 - fu) + soft[j][i + 1][k] * fu) * (16 - fv) + (soft[j + 1][i][k] * (16 - fu) + soft[j + 1][i + 1][k] * fu) * fv) >> 16 << 5 * k;
        if (x >= 64 && x < 192 && y >= 32 && y < 160) if (const u16 own_ = icon((x - 64) >> 2, (y - 32) >> 2)) c = own_;
        to[y * 256 + x] = c;
    }
    artStands(id);
}
std::string coverAt(const std::string &path, const char *code) {      // in the row's order; "": it has none
    const std::string covers = std::string(sys().isRunFromSD() ? "sd" : "fat") + ":/_nds/TWiLightMenu/boxart/";
    for (const std::string &at : {NavBeside::file(path, NavBeside::Cover), covers + path.substr(path.rfind('/') + 1) + ".png", covers + code + ".png"}) if (access(at.c_str(), F_OK) == 0) return at;
    return "";
}
bool scanOpens(int id, const char *code) {              // the large one, if there is one: 768 x 680
    char path[128]; NavGameIdentity::keptPath(path, sizeof(path), ms().secondaryDevice ? "fat" : "sd", "coverart", code, "-front.bin");
    FILE *const f = code[0] ? fopen(path, "rb") : nullptr; if (!f) return false;
    u8 h[32]; std::unique_ptr<u16[]> row(new (std::nothrow) u16[ScanW]);
    if (!row || fread(h, 1, 32, f) != 32 || memcmp(h, "TWCI", 4) || h[4] != 1 || (h[12] | h[13] << 8) != ScanW || (h[14] | h[15] << 8) != ScanH) { fclose(f); return false; }
    int last = -1; scanFrom = stripOf([&](int x, int y) -> u32 { if (y != last) { last = y; if (fseek(f, 32 + y * ScanH / 256 * ScanW * 2, SEEK_SET) || fread(row.get(), 2, ScanW, f) != ScanW) row[x * 3] = 0; } return row[x * 3]; }) * ScanW / 128;
    scanFile = f; scanRow = 0; artBegins(id); return true;
}
bool scanStep() {                                       // two rows of it for one, two dots of each for one. false: the card has refused
    const int w = ScanW - scanFrom, h = w * 3 / 4, y0 = (ScanH - h) / 12; std::unique_ptr<u16[]> rows(new (std::nothrow) u16[ScanW * 2]); if (!rows) return false;
    for (const int end = std::min(192, scanRow + ScanStep); scanRow < end; ++scanRow) {
        if (fseek(scanFile, 32 + (y0 + scanRow * h / 192) * ScanW * 2, SEEK_SET) || fread(rows.get(), 2, ScanW * 2, scanFile) != ScanW * 2) return false;
        u16 *const to = all->top.dots + scanRow * 256;
        for (int x = 0; x < 256; ++x) { const u16 *const p = rows.get() + scanFrom + x * w / 256; u32 sum = 0x00400802; for (const int i : {0, 1, ScanW, ScanW + 1}) sum += (p[i] | u32(p[i]) << 16) & 0x03E07C1F; sum = sum >> 2 & 0x03E07C1F; to[x] = u16(0x8000 | sum | sum >> 16); }
    }
    return true;
}
bool coverStep() {                                      // true: there was something to do
    if (scanFile) {
        const bool ok = scanStep(); if (ok && scanRow < 192) return true;
        fclose(scanFile); scanFile = nullptr; const int id = coverReads; coverReads = -1; if (ok) artStands(id); else iconStands(id); return true;
    }
    if (coverReads < 0) {
        const State &s = all->rules.s; const auto due = [](int k) { const Game &g = all->games[k]; return k >= 0 && k < count && (k || !nobody()) && g.none && !g.has && !g.gone; }; int k = coverDue; coverDue = -1;
        if (k < 0 && due(s.sel)) k = s.sel;
        for (int i = 0; k < 0 && i < count; ++i) if (due(i)) k = i;
        if (k < 0) return false;
        char code[5] = {}; if (FILE *f = fopen(pathOf(k), "rb")) { if (fseek(f, 0x0C, SEEK_SET) || fread(code, 1, 4, f) != 4) code[0] = 0; fclose(f); }
        if (scanOpens(k, code)) { coverReads = k; return true; }
        const std::string at = coverAt(pathOf(k), code); if (at.empty()) { iconStands(k); return true; }
        coverJobDrop(); coverLoadStart(at.c_str(), nullptr, 0); coverReads = k; return true;
    }
    const CoverLoad now = coverLoadStep(); if (now == CoverLoad::Busy) { swiWaitForVBlank(); return true; }      // (it is worked out while this thread waits)
    const int id = coverReads; coverReads = -1; CoverPixels image; unsigned w = 0, h = 0;
    if (now != CoverLoad::Ready || !coverLoadTake(image, w, h) || !w || !h || w > 256 || h > 192) { iconStands(id); return true; }
    const u8 *const p = image.data(); const int W = w, H = h;
    const auto dot = [=](int X, int Y) -> u16 {
        X = std::max(0, X); Y = std::max(0, Y); const int x = std::min(W - 1, X >> 4), y = std::min(H - 1, Y >> 4), fx = X & 15, fy = Y & 15, r = x + 1 < W ? 4 : 0, d = y + 1 < H ? W * 4 : 0; const u8 *const q = p + (y * W + x) * 4; u16 c = 0x8000;
        for (int k = 0; k < 3; ++k) c |= (((q[k] * (16 - fx) + q[k + r] * fx) * (16 - fy) + (q[k + d] * (16 - fx) + q[k + d + r] * fx) * fy) >> 11) << 5 * k;
        return c;
    };
    artFills(id, W, H, stripOf([&](int x, int y) { return u32(dot(x * W >> 4, y * H >> 4)); }) * W / 128, dot);
    return true;
}
QS_STAYS void coverStops() { if (scanFile) { fclose(scanFile); scanFile = nullptr; } else if (coverReads >= 0) coverLoadCancel(); coverReads = coverDue = -1; }
