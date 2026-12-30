// The same driver compiled for the host, so armsim's ARM run can be checked
// against it byte for byte: a simulator that gets one instruction wrong
// cannot also reproduce a whole frame of the rasteriser exactly.
#include "driver.cpp"
#include <cstdio>
#include <vector>
int main(int argc, char **argv) {
    // args: out.bin yaw tilt lift scale interior hinge extraction which itemYaw itemZoom art.bin inside.bin
    if (argc < 13) return 2;
    Job j{};
    j.yaw = atoi(argv[2]); j.tilt = atoi(argv[3]); j.lift = atoi(argv[4]); j.scale = atoi(argv[5]);
    j.interior = atoi(argv[6]); j.hinge = atoi(argv[7]); j.extraction = atoi(argv[8]); j.which = atoi(argv[9]);
    j.itemYaw = atoi(argv[10]); j.itemZoom = atoi(argv[11]);
    std::vector<uint16_t> cover(128 * 128 * 2 + 16 * 128), inside(3 * 128 * 128), plastic(128 * 128);
    FILE *f = fopen(argv[12], "rb"); fseek(f, 32, SEEK_SET); fread(cover.data(), 2, cover.size(), f); fclose(f);
    f = fopen(argv[13], "rb"); fseek(f, 32, SEEK_SET); fread(inside.data(), 2, inside.size(), f); fclose(f);
    GameCaseInteriorRaster::casePlastic(plastic.data());
    std::vector<uint16_t> frame(Pixels, 0); std::vector<uint8_t> alpha(Pixels, 0);
    j.front = cover.data(); j.back = cover.data() + 16384; j.spine = cover.data() + 32768;
    j.manualBack = inside.data(); j.manualFront = inside.data() + 16384; j.label = inside.data() + 32768;
    j.plastic = plastic.data(); j.frame = frame.data(); j.alpha = alpha.data();
    caseFrame(&j);
    f = fopen(argv[1], "wb"); fwrite(frame.data(), 2, frame.size(), f); fwrite(alpha.data(), 1, alpha.size(), f); fclose(f);
    return 0;
}
