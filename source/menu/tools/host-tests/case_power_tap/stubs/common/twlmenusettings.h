#pragma once
// Host stub (tools/host-tests/case_power_tap): the settings gameCase.cpp reads.
struct HostSettings {
    bool showBoxArt = true, gamePreview = false, macroMode = false, showPhoto = false;
    int secondaryDevice = 0;
    int cursorPosition[2] = {0, 0}, pagenum[2] = {0, 0};
};
HostSettings &ms();
