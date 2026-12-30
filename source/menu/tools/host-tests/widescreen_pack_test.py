#!/usr/bin/env python3
"""common/widescreenPack.h finds every patch of the real widescreen.pck, packed here from resources/widescreen by resources/pack.py:
at its place, with its length and its bytes, also the empty ones (those games need only the wide screen)."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, subprocess, sys, tempfile
ROOT = pathlib.Path(__file__).resolve().parents[2]
CPP = r'''
#include <cstdlib>
#include <string>
#include "common/widescreenPack.h"
int main(int, char **a) {
	FILE *pack = fopen(a[1], "rb"), *names = fopen(a[2], "r"); char name[256]; int all = 0, bad = 0;
	while (fgets(name, sizeof name, names)) {
		name[strcspn(name, "\n")] = 0; ++all;
		uint32_t offset = 0, size = 0; std::string want, got; int c;
		FILE *one = fopen((std::string(a[3]) + "/" + name).c_str(), "rb"); while ((c = fgetc(one)) != EOF) want += char(c); fclose(one);
		if (WidescreenPack::find(pack, std::string(name, 4).c_str(), strtoul(name + 5, nullptr, 16), offset, size)) {
			got.resize(size); fseek(pack, offset, SEEK_SET);
			if (fread(&got[0], 1, size, pack) == size && got == want) continue;
		}
		if (++bad < 6) printf("not found, or another one: %s\n", name);
	}
	printf("%s: %d of %d real widescreen patches found\n", bad || all < 500 ? "FAIL" : "PASS", all - bad, all);
	return bad || all < 500;
}'''
with tempfile.TemporaryDirectory() as td:
    td = pathlib.Path(td); wide = ROOT / "resources/widescreen"; (td / "t.cpp").write_text(CPP)
    (td / "names").write_text("".join(sorted(p.name + "\n" for p in wide.iterdir() if p.suffix in (".bin", ".ips"))))
    subprocess.run([sys.executable, "-B", ROOT / "resources/pack.py", wide, "-o", td / "pck"], check=True)
    subprocess.run(["clang++", "-std=c++17", "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-I", ROOT / "universal/include", td / "t.cpp", "-o", td / "t"], check=True)
    sys.exit(subprocess.run([td / "t", td / "pck", td / "names", wide]).returncode)
