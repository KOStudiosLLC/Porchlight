	const bool rtl = ms().rtl();
	const Alignment side = rtl ? Alignment::right : Alignment::left;
	const int x = rtl ? 256 - 4 : 4;
	clearText();
	printLarge(false, x, 4, "Couldn't save your changes", side);
	printSmall(false, x, 24, "Check your SD card on a computer.", side);
	printSmall(false, x, 54, "\uE000 Leave anyway   \uE001 Back", side);
	updateText(true);
	updateText(false);
