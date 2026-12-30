#pragma once
// ONE LIGHT for every 3D object on the top screen (owner, 2026-09-22: "one
// light for everything" - the folder, the game case, the card, the manual, the
// plaques and the Back arrow; their shading, the shadows they cast on
// themselves and the shadows they cast on the floor).
//
// The direction the light TRAVELS, as a Q12 unit vector in an object's own
// axes: x right, y down, z away from the viewer. From the right, a little
// above and in front - the side every material here already takes as lit
// (lit top and right faces, shaded left and underside). The owner chose this
// light from rendered options on 2026-09-22 ("your pick on the shadows is
// good"): low enough that a card standing in a folder throws its shadow
// BESIDE it onto the folder's back, where he expected to see it, rather than
// down behind the front flap. It is (-3, 1, 3) normalised.
//
// Anything that casts or receives a shadow reads these three numbers and
// nothing else. A surface that needs a different rule (the floor's contact
// shadow, say) states it as a named exception next to its own code, derived
// from these.
namespace StageLight {
constexpr int X = -2819, Y = 940, Z = 2819;
}
