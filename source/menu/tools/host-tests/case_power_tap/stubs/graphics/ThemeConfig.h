#pragma once
// Host stub (tools/host-tests/case_power_tap): no photo in the theme's window.
struct HostTheme { bool renderPhoto() const { return false; } };
inline HostTheme theTheme;
inline HostTheme &tc() { return theTheme; }
