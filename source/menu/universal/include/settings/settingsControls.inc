void SettingsGUI::processInputs(int pressed, touchPosition &touch)
{
	if (asksToKeep()) {
		// Only a new press after the first half second: one held on, or two in a row, say nothing about a picture not seen yet.
		const int fresh = pageFresh() & (KEY_A | KEY_B);
		if (fresh && _keepLeft <= KeepPictures - 30) answerKeep(!(fresh & KEY_B));
		return;
	}

	if (currentMacroMode && lcdSwapped && (pressed & KEY_B)) {
		swapScreens();
		return;
	}

	if (!lcdSwapped) {
		// The pen on the bar: its arrows turn the page, the name between them leaves.
		if ((pressed & KEY_TOUCH) && touch.py >= 170 && !inSub()) {
			if (touch.px < 48) pressed |= KEY_L;
			else if (touch.px >= 208) pressed |= KEY_R;
			else if (touch.px >= 72 && touch.px < 184) pressed |= KEY_B;
		}
		if ((pressed & KEY_B || pressed & KEY_A) && inSub()) {
			pageBack();
			// In a list the cursor sets the value at once. A keeps it; B puts back what it was when the list opened.
			if (_choosing) {
				leaveChoice(!(pressed & KEY_B));
				return;
			}
			if (pressed & KEY_B) {
				if (auto number = std::get_if<Option::Int>(&_subOption->action())) number->revert();
				if (auto name = std::get_if<Option::Str>(&_subOption->action())) name->revert();
			}
			exitSub();
			return;
		} else if (pressed & KEY_B && !inSub()) {
			saveAndExit(currentTheme);
		}

		if ((pressed & (KEY_LEFT | KEY_RIGHT)) && !inSub() && _pages[_selectedPage].options()[_selectedOption].onlyWithA()) {
			pressed &= ~(KEY_LEFT | KEY_RIGHT);
			pageWrong();
		}

		if (pressed & KEY_RIGHT) {
			pageSelect();
			setOptionNext();
		}

		if (pressed & KEY_LEFT) {
			pageSelect();
			setOptionPrev();
		}

		if (pressed & KEY_DOWN) {
			pageSelect();
			incrementOption();
		}

		if (pressed & KEY_UP) {
			pageSelect();
			decrementOption();
		}

		if ((pressed & KEY_X || pressed & KEY_R) && !inSub()) {
			pageSwitch(178);
			titleDisplayLength = 0;
			rotatePage(1);
		}

		if ((pressed & KEY_Y || pressed & KEY_L) && !inSub()) {
			pageSwitch(76);
			titleDisplayLength = 0;
			rotatePage(-1);
		}

		if (pressed & KEY_A && !inSub()) {
			auto &opt = _pages[_selectedPage].options()[_selectedOption];
			if (opt.action_sub().has_sub()) {
				if (auto choice = opt.action_sub().sub(); choice && !choice->values().empty()) {
					pageLaunch();
					titleDisplayLength = 0;
					enterSub(std::move(choice));
				} else {
					pageWrong();
				}
			} else if (opt.byList) {
				pageLaunch();
				titleDisplayLength = 0;
				enterChoice();
			} else {
				setOptionNext();
			}
		}
	}
}

static bool wasOptionModified(Option& option) {
	if (auto action = std::get_if<Option::Bool>(&option.action())) {
		return action->was_modified();
	}
	if (auto action = std::get_if<Option::Int>(&option.action())) {
		return action->was_modified();
	}
	if (auto action = std::get_if<Option::Str>(&option.action())) {
		return action->was_modified();
	}
	if (auto action = std::get_if<Option::Nul>(&option.action())) {
		return action->was_modified();
	}
	return false;
}

void SettingsGUI::draw()
{
	if (_selectedPage < 0 || (int)_pages.size() < 1 || _selectedPage >= (int)_pages.size())
		return;

	if (asksToKeep()) {
		drawKeep();
		return;
	}

	if (inSub()) {
		drawSub();
		return;
	}

	/*if (_isSaved) {
		clearText();
		printSmall(false, 4, 2, "Settings saved.");
		return;
	} else if (_isExited) {
		clearText();
		printSmall(false, 4, 2, "Saving settings...");
		return;
	}*/

	clearText();
	drawTopText();

	// If the language is set to RTL, mirror everything
	if (ms().rtl()) {
		printLarge(false, SCREEN_WIDTH - 6, 1, titleDisplayLength>=60*4 ? STR_(SELECT_SEE_DESC_VER) : _pages[_selectedPage].title().c_str(), Alignment::right);

		std::string str;
		for (int i = _topCursor; i < _bottomCursor; i++) {
			auto &option = _pages[_selectedPage].options()[i];
			int selected = option.selected();

			if (i == _selectedOption) {
				if (currentTheme == 4) {
					printSmall(false, SCREEN_WIDTH - 4, 29 + (i - _topCursor) * 14, "<", Alignment::right);
				}
				// print scroller on the other side
				drawScroller(30 + i * CURSOR_HEIGHT / _pages[_selectedPage].options().size() + 1, (CURSOR_HEIGHT / _pages[_selectedPage].options().size() + 1), true);
			}

			bool modified = wasOptionModified(option);

			printSmall(false, SCREEN_WIDTH - 12, 30 + (i - _topCursor) * 14, _pages[_selectedPage].options()[i].displayName().c_str(), Alignment::right, (i == _selectedOption && currentTheme != 4) ? FontPalette::user : FontPalette::regular);
			if (selected < 0) continue;

			str = _pages[_selectedPage].options()[i].labels()[selected];
			if (modified)
				str += "*";
			printSmall(false, 12, 30 + (i - _topCursor) * 14, str.c_str(), Alignment::left, (i == _selectedOption && currentTheme != 4) ? FontPalette::user : FontPalette::regular);
		}
	} else {
		printLarge(false, 6, 1, titleDisplayLength>=60*4 ? STR_(SELECT_SEE_DESC_VER) : _pages[_selectedPage].title().c_str());

		std::string str;
		for (int i = _topCursor; i < _bottomCursor; i++) {
			auto &option = _pages[_selectedPage].options()[i];
			int selected = option.selected();

			if (i == _selectedOption) {
				if (currentTheme == 4) {
					printSmall(false, 4, 29 + (i - _topCursor) * 14, ">");
				}
				// print scroller on the other side
				drawScroller(30 + i * CURSOR_HEIGHT / _pages[_selectedPage].options().size() + 1, (CURSOR_HEIGHT / _pages[_selectedPage].options().size() + 1), false);
			}

			bool modified = wasOptionModified(option);

			printSmall(false, 12, 30 + (i - _topCursor) * 14, _pages[_selectedPage].options()[i].displayName().c_str(), Alignment::left, (i == _selectedOption && currentTheme != 4) ? FontPalette::user : FontPalette::regular);
			if (selected < 0) continue;

			str = _pages[_selectedPage].options()[i].labels()[selected];
			if (modified)
				str += "*";

			printSmall(false, SCREEN_WIDTH - 12, 30 + (i - _topCursor) * 14, str.c_str(), Alignment::right, (i == _selectedOption && currentTheme != 4) ? FontPalette::user : FontPalette::regular);
		}
	}

	// Divide CURSOR_HEIGHT into _subOption->values().size() pieces and get the ith piece.
	// Integer division is good enough for this case.
	// int scrollSections = CURSOR_HEIGHT / _pages[_selectedPage].options().size() + 1;
	// // Print a nice thick scroller.
	// printSmall(false, 252, (scrollSections * (_selectedOption)) + CURSOR_MIN, "|");
	// printSmall(false, 254, (scrollSections * (_selectedOption)) + CURSOR_MIN, "|");

	printSmall(false, 0, 173, "TWiLight Menu++", Alignment::center);
	printSmall(false, 2, 173, "<  / "); // L / Y
	printSmall(false, 256 - 2, 173, " /  >", Alignment::right); // R / X

	updateText(false);
	updateText(true);
}

void SettingsGUI::setTopText(const std::string &text)
{
	_topText.clear();
	_topTextLines = 0;
	if (text.empty()) return;   // a line that explains itself has no sentence
	std::u16string rest(FontGraphic::utf8to16(text));
	// Process comment to stay within the box. A line break in the words ends a line, what stands behind it wraps by itself.
	for (bool more = true; more;) {
		const std::size_t end = rest.find(u'\n');
		more = end != std::u16string::npos;
		std::u16string _topTextStr = rest.substr(0, end);
		if (more) rest = rest.substr(end + 1);
		std::vector<std::u16string> words;
		std::size_t pos;

		while ((pos = _topTextStr.find(' ')) != std::string::npos) {
			words.push_back(_topTextStr.substr(0, pos));
			_topTextStr = _topTextStr.substr(pos + 1);
		}
		if (_topTextStr.size())
			words.push_back(_topTextStr);
		std::u16string temp;
		for (auto word : words) {
			// Split word if the word is too long for a line
			int width = calcSmallFontWidth(word);
			if (width > 240) {
				if (temp.length()) {
					_topText += temp + u"\n";
					_topTextLines++;
					temp = u"";
				}
				for (int i = 0; i < width/240.0; i++) {
					word.insert((float)((i + 1) * word.length()) / ((width/240) + 1), u"\n");
				}
				_topText += word + u"\n";
				_topTextLines++;
				continue;
			}

			width = calcSmallFontWidth(temp + u" " + word);
			if (width > 240) {
				_topText += temp + u"\n";
				_topTextLines++;
				temp = word;
			} else {
				temp += temp.empty() ? word : u" " + word;
			}
		}
		if (temp.size() || (more && words.empty())) {
			_topText += temp + (more ? u"\n" : u"");
			_topTextLines++;
		}
	}

	// Ensure there are no newlines at the beggining / end
	while (_topText[0] == '\n')
		_topText = _topText.substr(1);
	while (!_topText.empty() && _topText.back() == '\n')
		_topText.pop_back();
}

void SettingsGUI::drawSub()
{
	clearText();
	drawTopText();
	int selected = _subOption->selected();

	if (ms().rtl()) {
		printLarge(false, SCREEN_WIDTH - 6, 1, titleDisplayLength>=60*4 ? STR_(SELECT_SEE_DESC_VER) : _subOption->displayName().c_str(), Alignment::right);
		for (int i = _subTopCursor; i < _subBottomCursor; i++) {
			if (i == selected) {
				if (currentTheme == 4) {
					printSmall(false, SCREEN_WIDTH - 4, 29 + (i - _subTopCursor) * 14, "<", Alignment::right);
				}

				// print scroller on the other side
				drawScroller(30 + i * CURSOR_HEIGHT / _subOption->labels().size() + 1, (CURSOR_HEIGHT / _subOption->labels().size() + 1), true);
			}

			printSmall(false, SCREEN_WIDTH - 12, 30 + (i - _subTopCursor) * 14, _subOption->labels()[i].c_str(), Alignment::right, (i == selected && currentTheme != 4) ? FontPalette::user : FontPalette::regular);
		}
	} else {
		printLarge(false, 6, 1, titleDisplayLength>=60*4 ? STR_(SELECT_SEE_DESC_VER) : _subOption->displayName().c_str());
		for (int i = _subTopCursor; i < _subBottomCursor; i++) {
			if (i == selected) {
				if (currentTheme == 4) {
					printSmall(false, 4, 29 + (i - _subTopCursor) * 14, ">");
				}

				// print scroller on the other side
				drawScroller(30 + i * CURSOR_HEIGHT / _subOption->labels().size() + 1, (CURSOR_HEIGHT / _subOption->labels().size() + 1), false);
			}

			printSmall(false, 12, 30 + (i - _subTopCursor) * 14, _subOption->labels()[i].c_str(), Alignment::left, (i == selected && currentTheme != 4) ? FontPalette::user : FontPalette::regular);
		}
	}

	printSmall(false, 0, 173, "TWiLight Menu++", Alignment::center);

	updateText(false);
	updateText(true);
}

void SettingsGUI::drawTopText()
{
	if (ms().rtl()) {
		printSmall(true, SCREEN_WIDTH - 4, 0, titleDisplayLength>=60*4 ? STR_(SELECT_SETTING_LIST) : STR_(NDS_BOOTSTRAP_VER) + " " + bsVerText[ms().bootstrapFile], Alignment::right);
	} else {
		printSmall(true, 4, 0, titleDisplayLength>=60*4 ? STR_(SELECT_SETTING_LIST) : STR_(NDS_BOOTSTRAP_VER) + " " + bsVerText[ms().bootstrapFile]);
	}
	if (_topTextLines < 6 || currentTheme == 4)
		printSmall(true, 256 - 4, 174, kitVerText, Alignment::right);
	printSmall(true, 0, (currentTheme == 4 ? 96 : 138) - (calcSmallFontHeight(_topText) / 2), _topText, Alignment::center);
}

void SettingsGUI::rotatePage(int rotateAmount)
{
	// int pageIndex = (_selectedPage + rotateAmount) % (_pages.size());
	int pageIndex = (_selectedPage + rotateAmount);
	if (pageIndex < 0) pageIndex = _pages.size()-1;
	else if (pageIndex > ((int)_pages.size()) - 1) pageIndex = 0;
	_selectedPage = pageIndex;
	_bottomCursor = std::min<int>(_pages[_selectedPage].options().size(), MAX_ELEMENTS);
	_topCursor = 0;
	_topText.clear();
	_selectedOption = 0;
	rotateOption(0);
}

void SettingsGUI::rotateOptionValue(int rotateAmount)
{
	// Only the main menu pages have left-right option values. Sub menus only control one Option.
	if (inSub())
		return;
	if (_pages[_selectedPage].options().size() == 0) return;

	auto &selectedOption = _pages[_selectedPage].options()[_selectedOption];
	int currentValueIndex = selectedOption.selected();
	int nextValueIndex = (currentValueIndex + rotateAmount + selectedOption.values().size()) % (selectedOption.values().size());
	if (currentValueIndex == -1)
		nextValueIndex = 0;
	selectedOption.choose(nextValueIndex);
	clearText();
}

void SettingsGUI::enterChoice()
{
	auto &option = _pages[_selectedPage].options()[_selectedOption];
	_choosing = _inSub = true;
	_choice = std::max(option.selected(), 0);
	_subOption = std::make_unique<Option>(option);
	_subOption->action() = Option::Int(&_choice);
	int count = 0;
	for (auto &value : _subOption->values()) value = count++;
	setTopText(option.longDescription());
	_subTopCursor = std::max(_choice + 1 - MAX_ELEMENTS, 0);
	_subBottomCursor = std::min(_subTopCursor + MAX_ELEMENTS, count);
	clearText();
}

void SettingsGUI::leaveChoice(bool take)
{
	auto &option = _pages[_selectedPage].options()[_selectedOption];
	const int before = option.selected();
	if (take && (_choice != before || option.again)) {
		option.choose(_choice);
		if (option.tryOut) {
			option.tryOut();
			_keepBefore = before;
			_keepLeft = KeepPictures;
		}
	}
	exitSub();
}

bool SettingsGUI::keepTick()
{
	if (!asksToKeep()) return false;
	if (--_keepLeft == 0) answerKeep(false);
	return _keepLeft % 60 == 0;
}

void SettingsGUI::answerKeep(bool keep)
{
	auto &option = _pages[_selectedPage].options()[_selectedOption];
	pageBack();
	_keepLeft = 0;
	if (!keep) {
		option.choose(_keepBefore);
		option.tryOut();
	}
	titleDisplayLength = 0;
	clearText();
}

void SettingsGUI::drawKeep()
{
	auto &option = _pages[_selectedPage].options()[_selectedOption];
	clearText();
	clearScroller();
	drawTopText();
	if (ms().rtl()) printLarge(false, SCREEN_WIDTH - 6, 1, STR_(KEEP_THIS), Alignment::right);
	else printLarge(false, 6, 1, STR_(KEEP_THIS));
	printSmall(false, 0, 58, option.displayName() + ": " + option.labels()[option.selected()], Alignment::center);
	printSmall(false, 0, 86, STR_(KEEP_THIS_TEXT), Alignment::center);
	printLarge(false, 0, 104, std::to_string((_keepLeft + 59) / 60), Alignment::center);
	printSmall(false, 0, 173, STR_(KEEP_THIS_KEYS), Alignment::center);
	updateText(false);
	updateText(true);
}

void SettingsGUI::rotateOption(int rotateAmount)
{
	if (!inSub()) {
		// If we're not in the sub option menu, change the option.
		if ((_selectedOption + rotateAmount) < 0 || ((_selectedOption + rotateAmount) >= (int)_pages[_selectedPage].options().size())) {
			return;
		}

		if (_selectedOption + rotateAmount >= _bottomCursor) {
			_topCursor++;
			_bottomCursor++;
		}

		if (_selectedOption + rotateAmount < _topCursor) {
			_topCursor--;
			_bottomCursor--;
		}

		_selectedOption = (_selectedOption + rotateAmount) % (_pages[_selectedPage].options().size());
		auto &option = _pages[_selectedPage].options()[_selectedOption];
		const bool pressA = option.byList && !option.longDescription().empty();
		if (pressA) setTopText(option.longDescription() + " " + STR_(PRESS_A));
		if (!pressA || _topTextLines > 6) setTopText(option.longDescription());   // more lines do not fit
	} else if (_choosing) {
		const int next = _choice + rotateAmount;
		if (next < 0 || next >= (int)_subOption->values().size()) return;
		_choice = next;
		const int shift = next < _subTopCursor ? -1 : next >= _subBottomCursor ? 1 : 0;
		_subTopCursor += shift;
		_subBottomCursor += shift;
	} else {
		if (_pages[_selectedPage].options().size() == 0) return;
		// Change the sub option instead.
		// The opened choice already owns the list. Building it on every
		// repeat kept three copies of a card's fonts or themes at once.
		if (_subOption) {
			auto &sub = *_subOption;
			int currentValueIndex = sub.selected();

			// Update cursors.
			if ((currentValueIndex + rotateAmount) < 0 || ((currentValueIndex + rotateAmount) >= (int)sub.values().size())) {
				// Prevent overflows...
				return;
			}

			if (currentValueIndex + rotateAmount >= _subBottomCursor) {
				_subTopCursor++;
				_subBottomCursor++;
			}

			if (currentValueIndex + rotateAmount < _subTopCursor) {
				_subTopCursor--;
				_subBottomCursor--;
			}

			int nextValueIndex = (currentValueIndex + rotateAmount) % (sub.values().size());
			if (currentValueIndex == -1) {
				nextValueIndex = 0;
			}
			auto nextValue = sub.values()[nextValueIndex];

			if (auto subaction = std::get_if<Option::Bool>(&sub.action())) {
				subaction->set(*std::get_if<bool>(&nextValue));
			}

			if (auto subaction = std::get_if<Option::Str>(&sub.action())) {
				subaction->set(*std::get_if<cstr>(&nextValue));
			}

			if (auto subaction = std::get_if<Option::Int>(&sub.action())) {
				int value = *std::get_if<int>(&nextValue);
				subaction->set(value);
			}
			if (auto subaction = std::get_if<Option::Nul>(&sub.action())) {
				subaction->set();
			}
		}
	}

	clearText();
}
