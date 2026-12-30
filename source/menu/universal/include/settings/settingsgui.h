#pragma once
#ifndef _DSIMENUPP_SETTINGS_GUI_H_
#define _DSIMENUPP_SETTINGS_GUI_H_
#include <vector>
#include <algorithm>
#include <cstring>
#include <stdio.h>
#include "settingspage.h"
#ifndef HOME_GUEST_HW
#include "graphics/fontHandler.h"
#endif
#include "common/singleton.h"
#ifndef HOME_GUEST_HW
#include "version.h"
// The standalone page keeps its strings for the whole process.
#define STR_(name) STR_##name
#endif

#define MAX_ELEMENTS 9

class SettingsGUI
{
public:
  SettingsGUI()
      : _selectedPage(0), _selectedOption(0),_topCursor(0),_bottomCursor(0),
        _selectedSub(0), _inSub(false),
        _subTopCursor(0), _subBottomCursor(0),
        _isExited(false), _isSaved(false),
        _subOption(nullptr),
        _exitCallback(nullptr)
  {
    // The versions on the card: what the kit wrote next to its files, not what this program was built with.
    readVersion("/_nds/release-bootstrap.ver", bsVerText[0], sizeof(bsVerText[0]), "No version available");
    readVersion("/_nds/nightly-bootstrap.ver", bsVerText[1], sizeof(bsVerText[1]), "No version available");
    readVersion("/_nds/TWiLightMenu/kit.ver", kitVerText, sizeof(kitVerText),
#ifdef HOME_GUEST_HW
                "No version available");
#else
                VER_NUMBER);
#endif
  }
  ~SettingsGUI() {}

  // The first line of a small text file; `other` if there is no such file or nothing in it.
  static void readVersion(const char *path, char *text, size_t size, const char *other) {
    size_t n = 0;
    if (FILE *file = fopen(path, "rb")) {
      n = fread(text, 1, size - 1, file);
      fclose(file);
    }
    text[n] = 0;
    text[strcspn(text, "\r\n")] = 0;
    if (!text[0]) snprintf(text, size, "%s", other);
  }

public:
  /**
   * Processes inputs and modifies the state of the GUI
   */
  void processInputs(int inputs, touchPosition& touch);
  // C21: the macro-mode screen swap, acted by the main loop when SELECT's tap
  // is decided (SettingsInput::SelectTap) - never on SELECT's press.
  void swapScreens();

  // A new value that may leave no picture is on, and waits for A. keepTick() is one picture of that wait: true, draw again.
  // Without an answer the old value comes back; nothing is on the card before the page is left.
  bool asksToKeep() { return _keepLeft > 0; }
  bool keepTick();

  /**
   * Refreshes the text content of the GUI and re-draws
   * the scene.
   */
  void draw();

  /**
   * If we have exited settings and are waiting to
   * reboot into DSiMenu++
   */
  bool isExited() { return _isExited; }

  /**
   * Saves settings and prepares to exit the GUI.
   * This function writes settings to file and
   * freezes the GUI, but does not actually
   * reboot. To reboot, set the exit callback
   * using onExit.
   */
  void saveAndExit(int currentTheme);
  void toUpdates();   // the updates program; these come back only if it did not start
  void toStart();     // Porchlight from its beginning
  void toProgram(int n, const char **args);

private:
  /**
   * Sets the text at the top screen to
   * be printed next call of draw.
   */
  void setTopText(const std::string &text);

  void drawSub();

  void drawKeep();
  void answerKeep(bool keep);

  void drawTopText();

  /**
   * Enters the sub option mode, and will draw a sub option next call of draw if one
   * exists.
   */
  void enterSub(std::unique_ptr<Option> choice)
  {
    if (_inSub || !choice || choice->values().empty()) return;
    _inSub = true;
    _subOption = std::move(choice);
    setTopText(_subOption->longDescription());
    const int selected = _subOption->selected();
    _subTopCursor = std::max(0, selected + 1 - MAX_ELEMENTS);
    _subBottomCursor = std::min<int>(_subOption->values().size(), _subTopCursor + MAX_ELEMENTS);
  }

  /**
   * Opens the values of a line that Left and Right leave alone. The cursor moves over them, not over what is stored:
   * leaveChoice() stores the one it stands on, or none.
   */
  void enterChoice();
  void leaveChoice(bool take);

  /**
   * Exits the sub option mode and returns to the previous page.
   */
  void exitSub()
  {
    _inSub = false;
    _choosing = false;
    _selectedSub = 0;
    _subOption = nullptr;
    _subTopCursor = 0;
    _subBottomCursor = 0;
    rotateOption(0);
  }
  bool inSub() { return _inSub; }
  /**
   * Scrolls down the option list by one.
   */
  void incrementOption() { rotateOption(1); }

  /**
   * Scroll up the option list by one.
   */
  void decrementOption() { rotateOption(-1); }

  /**
   * Moves the value of currently selected option right.
   */
  void setOptionNext() { rotateOptionValue(1); }

  /**
   * Moves the value of the currently selected option left.
   */
  void setOptionPrev() { rotateOptionValue(-1); }

public:
  /**
   * Adds a settings page to the GUI.
   */
  SettingsGUI &addPage(SettingsPage &page)
  {
    _pages.emplace_back(std::move(page));
    return *this;
  }

  /**
   * After adding all the pages, set the initial cursors,
   * and other requirements to show page 0.
   */
  void show()
  {
    rotatePage(0);
  }

  /**
   * Sets the callback to be called when the
   * settings GUI exits.
   *
   * Do reboots, and any necessary cleanup here.
   */
  SettingsGUI &onExit(std::function<void(void)> callback)
  {
    _exitCallback = callback;
    return *this;
  }

private:
  /*
  * Sets the currently selected option to the next nth option.
  * Generally should be used with -1, or 1, or 0 to
  * refresh the current state, usually after a page switch.
  */
  void rotateOption(int rotateAmount);

  /*
  * Sets the value of the currently selected option
  * to the next nth value.
  * Generally should be used with -1, or 1, or 0 to
  * refresh the current state, usually after a page switch.
  */
  void rotateOptionValue(int rotateAmount);

  /*
  * Sets the current page to the next nth option.
  * Generally should be used with -1, or 1, or 0 to
  * refresh the current state, usually once on boot.
  */
  void rotatePage(int rotateAmount);

  int _selectedPage;
  int _selectedOption;

  // Cursors are used to keep track of scroll positions.
  int _topCursor;
  int _bottomCursor;

  int _selectedSub;
  bool _inSub;

  bool _choosing = false;   // the list is that of enterChoice(), and the cursor stands on this value
  int _choice = 0;

  static constexpr int KeepPictures = 10 * 60;
  int _keepLeft = 0;        // pictures until the old value comes back; 0: nothing is asked
  int _keepBefore = 0;      // the place of the old value in its list

  int _subTopCursor;
  int _subBottomCursor;

  bool _isExited;
  bool _isSaved;

  std::unique_ptr<Option> _subOption;
  std::vector<SettingsPage> _pages;
  std::u16string _topText;
  int _topTextLines;

  std::function<void(void)> _exitCallback;

  char bsVerText[2][25] = {{0}, {0}};
  char kitVerText[33] = {0};
};

#ifndef HOME_GUEST_HW
typedef singleton<SettingsGUI> settingsGui_s;
inline SettingsGUI &gui() { return settingsGui_s::instance(); }
#endif

#endif
