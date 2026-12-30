#include "navFileOpsCard.h"
#include <cassert>
#include <cstdio>
#include <unistd.h>
using namespace NavFileOps;
int main(int argc, char **argv) {
 assert(argc == 2);
 CardIo io;
 const std::string root = argv[1], a = root + "/a", b = root + "/b";
 Info before, after;
 assert(io.info(a, before) && !before.exists);
 assert(io.create(a, "abcdef") == Err::Ok);
 assert(io.create(a, "overwrite") == Err::Exists);
 assert(io.info(a, before) && before.exists && before.size == 6);
 assert(io.rename(a, b) == Err::Ok);
 assert(io.info(b, after) && before.id == after.id);
 assert(io.create(a, "keep") == Err::Ok);
 assert(io.rename(b, a) == Err::Exists);
 assert(io.overwrite(b, 2, "XY") == Err::Ok);
 std::string bytes;
 assert(io.read(b, bytes) && bytes == "abXYef");
 assert(io.overwrite(b, 6, "!") == Err::Ok);
 assert(io.read(b, bytes) && bytes == "abXYef!");
 assert(io.overwrite(root + "/missing", 0, "x") == Err::Missing);
 assert(io.makeDir(root + "/dir") == Err::Ok);
 assert(io.create(root + "/dir/child", "save") == Err::Ok);
 assert(io.removeDir(root + "/dir") == Err::NotEmpty);
 std::vector<DirEntry> entries;
 assert(io.list(root, entries) && entries.size() == 3);
 assert(io.remove(root + "/dir/child") == Err::Ok);
 assert(io.removeDir(root + "/dir") == Err::Ok);
 assert(io.remove(a) == Err::Ok && io.remove(b) == Err::Ok);
 puts("PASS card adapter: exclusive create, identity, no replacement, no truncation, checked empty-folder removal");
}
