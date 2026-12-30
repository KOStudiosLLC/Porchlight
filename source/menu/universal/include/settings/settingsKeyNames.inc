std::string keyString(u16 pressed) {
	std::string keys = "";

	if (pressed & KEY_L)
		keys += " ";
	if (pressed & KEY_R)
		keys += " ";
	if (pressed & KEY_UP)
		keys += " ";
	if (pressed & KEY_DOWN)
		keys += " ";
	if (pressed & KEY_LEFT)
		keys += " ";
	if (pressed & KEY_RIGHT)
		keys += " ";
	if (pressed & KEY_START)
		keys += "START ";
	if (pressed & KEY_SELECT)
		keys += "SELECT ";
	if (pressed & KEY_A)
		keys += " ";
	if (pressed & KEY_B)
		keys += " ";
	if (pressed & KEY_X)
		keys += " ";
	if (pressed & KEY_Y)
		keys += " ";
	if (pressed & KEY_TOUCH)
		keys += STR_(TOUCH) + " ";

	return keys.substr(0, keys.size() - 1); // Remove trailing space
}
