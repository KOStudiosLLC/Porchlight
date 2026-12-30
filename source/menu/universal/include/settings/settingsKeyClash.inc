static int hotkeyClash(uint32_t set, bool screenSwap, std::string &clashText) {
	NavArb::Row gameRows[SettingsInput::MaxGameRows];
	int homeRow = -1, swapRow = -1;
	const unsigned rowCount = SettingsInput::gameHotkeyRows(gameRows, SettingsInput::MaxGameRows,
		bs().bootstrapHotkey, bs().screenSwapHotkey, &homeRow, &swapRow);
	const int clash = SettingsInput::gameHotkeyClash(gameRows, rowCount, set,
		screenSwap ? swapRow : homeRow,
		SettingsInput::hotkeyConditions(bs().preciseVolumeControl));
	if (clash >= 0)
		clashText = "Already in use: " + keyString(gameRows[clash].keys)
			+ " (" + SettingsInput::gameHotkeyName(gameRows[clash].action) + ")";
	else if (clash == -2)
		clashText = "Use two buttons, not the stylus";
	return clash;
}
