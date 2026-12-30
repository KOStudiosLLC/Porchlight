#pragma once
// One way to handle everything the player can look at in Details: the closed
// case, and the Game Card or the manual in hand. The D-pad turns it, L and R
// zoom it. Pure arithmetic. gameCase.cpp calls caseFrame() and
// GameCaseItem::handFrame() and nothing else to move them;
// tools/host-tests/case_handling_test.cpp calls exactly those two.
//
// The feel is the box's, which the owner likes. Turning: a tap turns it
// visibly, a hold speeds up for about a sixth of a second, and letting go
// stops it dead on the next frame. Zooming: a steady rate while held, stopping
// dead on release. Both are set by what the eye reads - how fast the object's
// edges cross the screen - not by raw angle or raw zoom units: a card a third
// the box's width, turned at the box's angle or grown at the box's rate per
// frame, moves its edges a third as far and feels sluggish. So every object
// gets the box's EDGE speeds at its own usual size, the box's ramp and the
// box's stop; only the angle and zoom units per frame differ.
//
// Angles are the platform's: 32768 units per turn. Zoom is Q12 (4096 = the
// object's usual size). Frames are display frames (59.83 a second).
#include <algorithm>

namespace GameCaseHandling {
// An object's handling: full turning speed (angle units a frame) and zoom
// rate (zoom units a frame).
struct Feel { int turnTop; int zoomStep; };

// The reference: the closed case at its usual size (Details, 1x zoom). Its
// outer edges sit 64 px either side of the axis it turns about. At full speed
// it turns 384 units a frame (252 degrees a second, 282 px/s at its edges);
// zooming it moves those edges 0.5 px a frame (30 px/s).
constexpr int BoxTurnTop = 384, BoxZoomStep = 32, BoxEdge = 64 * 256; // edge in Q8 pixels
// Every object zooms between three quarters and one and a half times its
// usual size.
constexpr int ZoomMin = 3072, ZoomMax = 6144;

// The model: the box's figure scaled by the box's edge over this object's
// edge (both at their usual size), so both edge speeds match the box's.
constexpr int forEdge(int boxFigure, int edgeQ8) { return (boxFigure * BoxEdge + edgeQ8 / 2) / edgeQ8; }
constexpr Feel feelForEdge(int edgeQ8) { return {forEdge(BoxTurnTop, edgeQ8), forEdge(BoxZoomStep, edgeQ8)}; }
// Frame n of a turning hold (1 = the first frame): a third of full speed plus
// a sixteenth for every frame held, capped at full speed - reached on the
// 11th frame whatever the object. For the box this is its old min(384, 128+24n).
// The pen: so far an object turns for a dot of its way, the side that faces the player staying under it. 81 units is a dot at the
// box's edge (32768 a turn, 64 dots from its axis); the others by their own edge, as with the arrows.
constexpr int BoxDotTurn = 81;
constexpr int dotTurn(const Feel &f) { return f.turnTop * BoxDotTurn / BoxTurnTop; }
constexpr int turnStep(const Feel &f, int heldFrames) { return std::min(f.turnTop, f.turnTop / 3 + f.turnTop * heldFrames / 16); }

// Every object the player can turn and zoom, with its usual on-screen size.
// Anything added later belongs here too, with its own measured edge;
// case_handling_test.cpp checks each edge against the object's real mesh and
// pose, and each object's real frame-by-frame handling against the model. An
// object that must feel different declares it here by name in `exception`
// (none do today) and says why.
struct Object { const char *name; int edgeQ8; Feel feel; const char *exception; };
// The Game Card in hand: its outline is 17 units either side of its axis
// (Scene::cartridge) and it is held at 2.4x (gameCaseItem.h place(), grow 240).
constexpr int CardEdge = 17 * 256 * 240 / 100;
// The manual in hand: 52 units either side (Scene::booklet), held at 1.2x.
constexpr int ManualEdge = 52 * 256 * 120 / 100;
inline constexpr Object Objects[] = {
    {"box", BoxEdge, feelForEdge(BoxEdge), nullptr},          // turn 384, zoom 32: the reference
    {"card", CardEdge, feelForEdge(CardEdge), nullptr},       // turn 602, zoom 50
    {"manual", ManualEdge, feelForEdge(ManualEdge), nullptr}, // turn 394, zoom 33
};
inline constexpr const Feel &Box = Objects[0].feel;
inline constexpr const Feel &Card = Objects[1].feel;
inline constexpr const Feel &Manual = Objects[2].feel;
inline const Feel &piece(int item) { return item == 0 ? Manual : Card; }
static_assert(Objects[0].feel.turnTop == BoxTurnTop && Objects[0].feel.zoomStep == BoxZoomStep,
              "the box is the reference and keeps its feel");

// What the player's hands are doing, as gameCaseTurn/gameCaseZoom last read
// the controls. `turn` and `zoom` are -1, 0 or 1.
struct Hands {
    int turn = 0, heldFrames = 0, zoom = 0;
    // The D-pad this frame: a fresh press, a release or a change of direction
    // starts the ramp again.
    void press(int direction, bool held) {
        if (!held || !direction || direction != turn) heldFrames = 0;
        turn = direction;
    }
    // A press while the case is not there to answer yet (it still flies in): kept for the four frames of a tap, then gone,
    // unless the key is still down.
    int kept = 0, keptFor = 0; bool keptHeld = false;
    void keep(int direction) { if (direction) { kept = direction; keptFor = 4; } keptHeld = direction != 0; }
    void keptFrame() { if (kept) { turn = kept; if (!--keptFor) { kept = 0; if (!keptHeld) turn = 0; } } }
    // Whether the player is turning or zooming right now (the POWER-tap look
    // never moves an object the player has hold of: navObjectLook.h).
    bool busy() const { return turn != 0 || zoom != 0 || pulls(); }
    // The pen has hold of it. The page's loop says how far it went (Q8 dots) whenever it comes round; each refresh takes a part
    // of what is still open, a smaller one the seldomer the loop comes: the turn is even though the loop is not. Let go in a movement it
    // goes on a little as fast as it went, and comes to rest.
    static constexpr int Quiet = 24, Fast = 14 * 256;
    bool pen = false; int open = 0, drift = 0, pulled = 0, since = 0, every = 1;
    void penMoves(int dots) { if (pen && since) every = std::min(since, 3); since = 0; pen = true; open += dots * 256; }
    void penUp() { pen = false; open = 0; }
    void penGone() { pen = false; open = drift = pulled = 0; }
    bool pulls() const { return pen || open || drift; }
    void penFrame() {                                          // one display frame
        if (turn || !pulls()) { if (turn) penGone(); pulled = 0; return; }
        constexpr int Part[4] = {0, 160, 102, 77};             // of 256
        if (pen) { ++since; pulled = open > -32 && open < 32 ? open : open * Part[every] / 256; open -= pulled; drift = std::clamp((drift * 3 + pulled) / 4, -Fast, Fast); }
        else { pulled = drift; drift = drift * 7 / 8; }
        if (!pen && drift > -Quiet && drift < Quiet) drift = 0;
    }
    struct Moved { bool turned, zoomed; };
    // One display frame of these hands on an object that handles like `f`:
    // turns `yaw` (subtracting, as the menu always has) and zooms `zoom`.
    // Says which of the two the hands did, so idle motion can take the other.
    Moved apply(const Feel &f, int &yaw, int &zoomValue) {
        const Moved moved{turn != 0 || pulls() || pulled, zoom != 0};
        if (turn) { ++heldFrames; yaw -= turn * turnStep(f, heldFrames); }
        else yaw -= pulled * dotTurn(f) / 256;
        if (zoom) zoomValue = std::clamp(zoomValue + zoom * f.zoomStep, ZoomMin, ZoomMax);
        return moved;
    }
};

// The closed case, one display frame in the player's hands.
inline Hands::Moved caseFrame(Hands &hands, int &yaw, int &zoom) { return hands.apply(Box, yaw, zoom); }

// The piece in hand stands with its front to the player and nobody turns it: as the booklet comes back from its pages.
inline void faceFront(Hands &hands, int &yaw) { hands = {}; yaw = 0; }

// Not handling, and not part of this model: the idle presentation with Auto
// on. Nothing pressed, the closed case follows GameCaseAutoMotion's curve and
// eases back to 1x; a piece in hand drifts 60 units a frame. The controls
// always take over from them.
}
