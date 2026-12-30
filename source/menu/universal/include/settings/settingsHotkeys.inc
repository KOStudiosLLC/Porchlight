void opt_set_hotkey_main(const bool screenSwap) {
	clearScroller();
	bool refreshText = true;
	u16 held = 0, set = 0, timer = 0;
	int buttonsHeld = 0;
	std::string keys = "";
	while (timer < 60 || !(buttonsHeld >= 2 || set == KEY_B)) {
		if (refreshText) {
			clearText(false);
			if (ms().rtl())
				printLarge(false, 256 - 4, 0, STR_(HOLD_1S_SET), Alignment::right);
			else
				printLarge(false, 4, 0, STR_(HOLD_1S_SET));

			keys = keyString(set);
			printSmall(false, 0, 48, keys, Alignment::center);
			if (screenSwap) {
				printSmall(false, 0, 170 - calcSmallFontHeight(STR_(HOLD_1S_SCREEN_SWAP_DETAILS)), STR_(HOLD_1S_SCREEN_SWAP_DETAILS), Alignment::center);
			} else {
				printSmall(false, 0, 170 - calcSmallFontHeight(STR_(HOLD_1S_DETAILS)), STR_(HOLD_1S_DETAILS), Alignment::center);
			}
			updateText(false);
			refreshText = false;
		}

		keyMusic();

		do {
			held = keyFrame();
			if (set)
				timer++;
		} while (held == set && timer < 60);

		if (held != set) {
			timer = 0;
			set = held;
			refreshText = true;
			buttonsHeld = 0;
			for(int i = 0; i < 16; i++) {
				if(set & BIT(i))
					buttonsHeld++;
			}
		}
	}

	// C8: refuse before storing. `refused` keeps the old hotkey untouched.
	bool refused = false;
	std::string clashText = "";

	// Holding *only* B cancels
	if(set == KEY_B) {
		keys = keyString(screenSwap ? bs().screenSwapHotkey : bs().bootstrapHotkey);
	} else {
		const int clash = hotkeyClash(set, screenSwap, clashText);
		if (clash >= 0 || clash == -2) {
			refused = true;
		} else {
			if (screenSwap) {
				bs().screenSwapHotkey = set;
			} else {
				bs().bootstrapHotkey = set;
			}
		}
	}

	if (!refused)
		keySound(true);
	else
		keySound(false);

	clearText(false);
	const std::string headline = refused
		? std::string("Not changed")
		: (set == KEY_B ? STR_(HOTKEY_SETTING_CANCELLED) : STR_(HOTKEY_SET));
	if (ms().rtl())
		printLarge(false, 256 - 4, 0, headline, Alignment::right);
	else
		printLarge(false, 4, 0, headline);
	printSmall(false, 0, 48, keys, Alignment::center);
	if (refused)
		printSmall(false, 0, 66, clashText.c_str(), Alignment::center);
	updateText(false);
	do {
		held = keyFrame();
	} while (held & set);

	clearText();
}

void opt_set_hotkey(void) {
	opt_set_hotkey_main(false);
}

void opt_set_screenswap_hotkey(void) {
	opt_set_hotkey_main(true);
}
