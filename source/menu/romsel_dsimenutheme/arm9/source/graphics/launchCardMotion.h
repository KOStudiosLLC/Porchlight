#pragma once
#include <nds/ndstypes.h>
// THE START'S MOVEMENT, a step a refresh. The clip's last picture shrinks into the place of a cartridge's label, a line of
// light goes down over it and leaves the game's own label, the finished card comes down onto the wall and stands there for
// half a second, draws back a little and dives into the slot between the screens. The owner chose it from films, 24 Dec 2026
// (#2 of three rests; the click has its own moment before the colour opens): nothing here is to be "tuned" without a new film.
namespace LaunchCardMotion {
// tables: tools/motion_tables.py
constexpr int Whole = 23, Wipe = 11, Rest = 30;      // the label is whole here; its light began here; the rest: ONE NUMBER, half a second
constexpr int Back = 5, Dive = 12, Press = 4, Open = 9, Flood = 17;
constexpr u16 ArriveZoom[] = {
    2675, 2434, 2215, 2016, 1838, 1680, 1542, 1423, 1323, 1241, 1177, 1129, 1097, 1080, 1075, 1075,
    1075, 1075, 1075, 1075, 1075, 1073, 1067, 1057, 1042, 1024, 1009, 1014, 1024, 1024,
};
constexpr s16 ArriveY[] = {
    1578, 1552, 1529, 1508, 1489, 1472, 1458, 1445, 1434, 1426, 1419, 1414, 1410, 1409, 1408, 1408,
    1408, 1408, 1408, 1408, 1408, 1408, 1408, 1408, 1408, 1424, 1432, 1424, 1408, 1408,
};
constexpr u8 ArriveLift[] = {
    16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16,
    16, 16, 16, 16, 16, 15, 13, 10, 6, 0, 0, 0, 0, 0,
};
constexpr u16 LeaveZoom[] = {
    1027, 1035, 1044, 1052, 1055, 1050, 1044, 1039, 1034, 1029, 1024, 1024, 1024, 1024, 1024, 1024,
    1024,
};
constexpr s16 LeaveY[] = {
    1398, 1374, 1346, 1322, 1312, 1343, 1402, 1488, 1605, 1753, 1932, 2143, 2387, 2663, 2974, 3318,
    3696,
};
constexpr u8 LeaveLift[] = {
    1, 3, 6, 9, 10, 8, 7, 6, 5, 4, 2, 1, 0, 0, 0, 0,
    0,
};
constexpr s16 SeatY[] = {
    3744, 3792, 3824, 3840, 4096, 4128, 4112, 4064, 4016, 3984, 3984, 4000,
};
constexpr s8 Give[] = {
    0, 1, 1, 2, 5, 4, 2, -1, -2, -1, 1, 0,
};
constexpr u16 Radius[] = {
    37, 54, 70, 85, 101, 115, 130, 144, 159, 173, 186, 200, 214, 227, 241, 254,
};
constexpr u8 Gleam[] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 2, 3,
    3, 4, 5, 5, 5, 5, 5, 4, 4, 3, 2, 2, 2, 1, 1, 2,
    2, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 9, 9,
    10, 10, 10, 11, 11, 11, 11, 11, 11, 11, 10, 10, 10, 9, 9, 8,
    7, 7, 6, 6, 5, 5, 4, 4, 3, 3, 2, 2, 2, 1, 1, 1,
    1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0,
};   // from 27 dots behind the light to 23 before it, by halves
constexpr s16 GleamAt[] = {
    -11, -2, 12, 29, 49, 70, 92, 113, 133, 150, 164, 173,
};   // from 6 refreshes after the label is whole
struct Turn { s16 zoom, y, turn, lean, wall, x = 0; };       // x: from the middle, 1/16 dot
constexpr Turn Fly[] = {      // the tile without a clip, from where it leaves the row; upright all the way: the layer takes the nearest dot, and a slight lean is stairs on its edges and in its print
    {410, 5600, -1024, 0, 0},
    {488, 5077, -965, 0, -18},
    {563, 4588, -806, 0, -38},
    {633, 4132, -580, 0, -57},
    {700, 3710, -318, 0, -73},
    {761, 3322, -51, 0, -83},
    {818, 2968, 200, 0, 88},
    {870, 2647, 422, 0, 87},
    {918, 2360, 605, 0, 81},
    {960, 2107, 749, 0, 72},
    {996, 1888, 855, 0, 60},
    {1027, 1702, 929, 0, 47},
    {1051, 1550, 976, 0, 35},
    {1068, 1432, 1003, 0, 23},
    {1075, 1348, 1017, 0, 14},
    {1075, 1297, 1023, 0, 6},
    {1075, 1280, 1024, 0, 2},
    {1075, 1284, 1024, 0, 0},
    {1073, 1294, 1024, 0, 0},
    {1067, 1312, 1024, 0, 0},
    {1057, 1337, 1024, 0, 0},
    {1042, 1369, 1024, 0, 0},
};
// end of the tables
constexpr int Arrived = sizeof(ArriveZoom) / sizeof(ArriveZoom[0]) - 1, Go = Whole + Rest;
// The clip is the label's own picture until the light has gone over it: between the strip with the name and the foot with the code, dots of 128
// on the card's face (its label is narrowed: LabelWide). Measured on 87 labels: sides and strip are the same on all, the foot is looked for on each.
// A card made from a box or from beads has neither strip nor foot: there the picture is the whole label.
constexpr int HoleX0 = 15, HoleX1 = 114, HoleDots = HoleX1 - HoleX0, LabelTop = 6, LabelEnd = 112, HoleRows = LabelEnd - LabelTop;
constexpr int StripEnd = 25, FootMost = 107, FootLeast = 99, FootMostly = 101;
inline int stripEnd(int x) { const int i = x < 64 ? x - HoleX0 : HoleX1 - 1 - x; return i < 11 ? 25 : i < 26 ? 26 : i < 32 ? 27 : i < 34 ? 26 : 25; }
inline int labelLeft(int y) { return y >= 104 ? y - 88 : y < 9 ? HoleX0 + 9 - y : HoleX0; }                        // the label's outline: its corner is cut
inline int labelRight(int y) { return HoleX1 - (y == 6 ? 4 : y == 7 ? 3 : y <= 9 ? 1 : y == 110 ? 1 : y == 111 ? 2 : 0); }
constexpr int Small = 7;                                       // from here on the clip is a picture on the card, not the layer behind it
constexpr int StageIn = 9, StageSteps = 7;                     // the theme's picture comes out of its own strongest colour
constexpr int LightRows = 6, Gone = 255;                      // how far it shines; the light has left the label
constexpr int FlyFrom = 3, FlyLow = 8, FlyHigh = 9;            // it leaves the row here; last seen on the lower screen; its label side is up from here on
constexpr int Flight = sizeof(Fly) / sizeof(Fly[0]), HandIn = 16;   // from the hand: it is on the tile's way after so many
// The way from a hand that holds it, `i` refreshes on, before HandIn: from there (its middle, 1/16 dot; its size, of 1024) onto the
// tile's way. It starts and ends softly and comes a little nearer in between (`up`: the sine of half a turn over it, of 4096).
inline int handEase(int i) { const int k = i * 4096 / HandIn; return (k * k >> 12) * (12288 - 2 * k) >> 12; }
inline Turn fromHand(int i, int x, int y, int zoom, int up) {
    const Turn &to = Fly[HandIn]; const int e = handEase(i);
    return {s16(zoom + ((to.zoom - zoom) * e >> 12) + (48 * up >> 12)), s16(y + ((to.y - y) * e >> 12) - (96 * up >> 12)), 1024, 0, 0, s16(x - 128 * 16 + (128 * 16 - x) * e / 4096)};
}
constexpr s8 TileGives[] = {0, 1, 2, 2, 1, -1, 0};             // the tile under the press, from the press on
struct Pose { int zoom, y, lift; };                            // of 1024; the card's middle, 1/16 dot; how far off the wall, of 16
inline Pose arrive(int t) { return t > Arrived ? Pose{ArriveZoom[Arrived], ArriveY[Arrived], 0} : Pose{ArriveZoom[t], ArriveY[t], ArriveLift[t]}; }
inline Pose leave(int q) { return {LeaveZoom[q - 1], LeaveY[q - 1], LeaveLift[q - 1]}; }          // 1 .. Back + Dive
inline Pose seat(int c) { return {1024, SeatY[c + Press < int(sizeof(SeatY) / 2) ? c + Press : int(sizeof(SeatY) / 2) - 1], 0}; }
inline int give(int c) { return c + Press < int(sizeof(Give)) ? Give[c + Press] : 0; }            // both screens go with the push and come back
// How far down the light is at `t`: rows below the top of the picture, `rows` in all with its own shine. 0: not begun; Gone: the label is whole.
inline int light(int t, int rows) { return t <= Wipe ? 0 : t >= Whole ? Gone : ((t - Wipe) * rows * 2 / (Whole - Wipe) + 1) / 2; }
}
