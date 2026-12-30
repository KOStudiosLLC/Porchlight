// The standalone program and the paused page build the exact same options.
	SettingsPage guiPage(STR_(GUI_SETTINGS));

	using TLanguage = TWLSettings::TLanguage;
	using TRegion = TWLSettings::TRegion;
	const bool porchlight = isDSiMode() && sys().isRunFromSD() && !ms().macroMode;

	using TTheme = TWLSettings::TTheme;
	using TDSiMusic = TWLSettings::TDSiMusic;
	using TSettingsMusic = TWLSettings::TSettingsMusic;
	using TSortMethod = TWLSettings::TSortMethod;
	//using TAKScrollSpeed = TWLSettings::TScrollSpeed;

	// Every look but the first is another menu, without Recent, Browse, Details and the cases. So while Porchlight is on,
	// this line stands at the very end of the last page: one press right on the first page took all of it away.
	const auto lookOption = [](SettingsPage &page) {
		page.option(STR_(USER_INTERFACE),
				STR_(DESCRIPTION_USER_INTERFACE),
				Option::Int((int *)&ms().theme),
				{"Porchlight (DSi)", STR_(NINTENDO_3DS), STR_(SEGA_SATURN), STR_(HOMEBREW_LAUNCHER), STR_(R4_ORIGINAL), STR_(WOOD), STR_(GAMEBOY_COLOR)},
				{TTheme::EThemeDSi, TTheme::ETheme3DS, TTheme::EThemeSaturn, TTheme::EThemeHBL, TTheme::EThemeR4, TTheme::EThemeWood, TTheme::EThemeGBC}).byList();
	};

	// A line that changes nothing in the menu that is on is not shown. What is stored for it stays as it is.
	const bool classicMenu = ms().showMainMenu || (ms().theme != TTheme::EThemeDSi && !ms().showSelectMenu);   // the DS Classic Menu can come up
	const bool listLook = ms().theme == TTheme::EThemeWood || ms().theme == TTheme::EThemeR4 || ms().theme == TTheme::EThemeGBC;

	// With Porchlight one line for the menu, the games and their names. What was chosen for the games before stays until this line is used;
	// a single game keeps its own in Details.
	const auto languageTaken = +[](int, int now) { ms().gameLanguage = ms().titleLanguage = TWLSettings::languageForGames(TLanguage(now)); };
	guiPage
		// Language
		.option(STR_(LANGUAGE),
				porchlight ? STR_(DESCRIPTION_LANGUAGE_ONE) : STR_(DESCRIPTION_LANGUAGE_1),
				porchlight ? Option::Int((int *)&ms().guiLanguage, languageTaken) : Option::Int((int *)&ms().guiLanguage),
				{STR_(SYSTEM),
				 "Bahasa Indonesia",
				 "Català",
				 "Čeština",
				 "Dansk",
				 "Deutsch",
				 "English",
				 "Español",
				 "Français",
				 "Italiano",
				 "Magyar",
				 "Nederlands",
				 "Norsk",
				 "Polski",
				 "Português (Portugal)",
				 "Português (Brasil)",
				 "Română",
				 "Suomi",
				 "Svenska",
				 "Tiếng Việt",
				 "Türkçe",
				 "Valencià",
				 "Ελληνικά",
				 "Български",
				 "Русский",
				 "Українська",
				 "עברית",
				 "العربية",
				 "中文 (简体)",
				 "中文 (繁體)",
				 "日本語",
				 "琉球諸語",
				 "한국어",
				 "қазақша",
				 "Galego"},
				{TLanguage::ELangDefault,
				 TLanguage::ELangIndonesian,
				 TLanguage::ELangCatalan,
				 TLanguage::ELangCzech,
				 TLanguage::ELangDanish,
				 TLanguage::ELangGerman,
				 TLanguage::ELangEnglish,
				 TLanguage::ELangSpanish,
				 TLanguage::ELangFrench,
				 TLanguage::ELangItalian,
				 TLanguage::ELangHungarian,
				 TLanguage::ELangDutch,
				 TLanguage::ELangNorwegian,
				 TLanguage::ELangPolish,
				 TLanguage::ELangPortuguese,
				 TLanguage::ELangPortugueseBrazil,
				 TLanguage::ELangRomanian,
				 TLanguage::ELangFinnish,
				 TLanguage::ELangSwedish,
				 TLanguage::ELangVietnamese,
				 TLanguage::ELangTurkish,
				 TLanguage::ELangValencian,
				 TLanguage::ELangGreek,
				 TLanguage::ELangBulgarian,
				 TLanguage::ELangRussian,
				 TLanguage::ELangUkrainian,
				 TLanguage::ELangHebrew,
				 TLanguage::ELangArabic,
				 TLanguage::ELangChineseS,
				 TLanguage::ELangChineseT,
				 TLanguage::ELangJapanese,
				 TLanguage::ELangRyukyuan,
				 TLanguage::ELangKorean,
				 TLanguage::ELangKazakh,
				 TLanguage::ELangGalician}).again();
	if (ms().theme != TTheme::EThemeDSi) lookOption(guiPage);   // the way back to Porchlight, where everybody finds it
	guiPage
		// Custom Theme
		.option(STR_(CUSTOM_THEME),
				STR_(DESCRIPTION_CUSTOM_THEME),
				Option::Nul(opt_theme_select),
				{STR_(PRESS_A)},
				{0});
	const bool otherLook = ms().theme != TTheme::EThemeDSi;   // Porchlight goes by none of these any more (TWLSettings::leaveOutGone)
	if (otherLook) guiPage
		.option(STR_(DSCLASSICMENU), STR_(DESCRIPTION_DSCLASSICMENU), Option::Bool(&ms().showMainMenu), {STR_(ON), STR_(OFF)}, {true, false}).byList()
		// Porchlight always opens its list, on one screen too
		.option("SELECT opens", STR_(DESCRIPTION_SELECTBUTTONOPTION), Option::Bool(&ms().showSelectMenu), {STR_(SELECT_MENU), STR_(DS_CLASSIC_MENU)}, {true, false});
	if (extraUIMusicInstalled) {
		guiPage
			.option(STR_(DSIMUSIC),
					STR_(DESCRIPTION_DSIMUSIC),
					Option::Int((int *)&ms().dsiMusic),
					{STR_(OFF), STR_(REGULAR)+" (DSi)", STR_(REGULAR)+" (3DS)", STR_(DSI_SHOP), "HBL", STR_(CUSTOM_THEME)},
					{TDSiMusic::EMusicOff, TDSiMusic::EMusicRegular, TDSiMusic::EMusicRegular3D, TDSiMusic::EMusicShop, TDSiMusic::EMusicHBL, TDSiMusic::EMusicTheme});
	} else {
		guiPage
			.option(STR_(DSIMUSIC),
					STR_(DESCRIPTION_DSIMUSIC),
					Option::Int((int *)&ms().dsiMusic),
					{STR_(OFF), STR_(ON), STR_(CUSTOM_THEME)},
					{TDSiMusic::EMusicOff, TDSiMusic::EMusicRegular, TDSiMusic::EMusicTheme});
	}
	guiPage
		.option(STR_(SETTINGSMUSIC),
				STR_(DESCRIPTION_SETTINGSMUSIC),
				Option::Int((int *)&ms().settingsMusic),
				{STR_(CURRENT_UI), STR_(OFF), STR_(NINTENDO_DSI), STR_(NINTENDO_3DS)},
				{TSettingsMusic::ESMusicTheme, TSettingsMusic::ESMusicOff, TSettingsMusic::ESMusicDSi, TSettingsMusic::ESMusic3DS})
		.option(STR_(FONT),
				STR_(DESCRIPTION_FONT),
				Option::Nul(opt_font_select),
				{STR_(PRESS_A)},
				{0})
		.option(STR_(USE_THEME_FONT),
				STR_(DESCRIPTION_USE_THEME_FONT),
				Option::Bool(&ms().useThemeFont),
				{STR_(YES), STR_(NO)},
				{true, false});
	if (classicMenu)
		guiPage.option(STR_(DS_CLASSIC_CUSTOM_FONT),
				STR_(DESCRIPTION_DS_CLASSIC_CUSTOM_FONT),
				Option::Bool(&ms().dsClassicCustomFont),
				{STR_(DEFAULT), STR_(CUSTOM_SPLASH)},
				{false, true});
	if (listLook)
		guiPage.option(STR_(CURSOR_ALWAYS_AT_START), STR_(DESCRIPTION_CURSOR_ALWAYS_AT_START), Option::Bool(&ms().cursorAlwaysAtStart), {STR_(YES), STR_(NO)}, {true, false});
	guiPage
		.option(STR_(SHOW_EMPTY_BOXES), STR_(DESCRIPTION_SHOW_EMPTY_BOXES), Option::Bool(&ms().hideEmptyBoxes), {STR_(SHOW), STR_(HIDE)}, {false, true})
		.option(STR_(SORT_METHOD), STR_(DESCRIPTION_SORT_METHOD), Option::Int((int *)&ms().sortMethod), {STR_(ALPHABETICAL), STR_(RECENT), STR_(MOST_PLAYED), STR_(FILE_TYPE), STR_(CUSTOM)}, {TSortMethod::ESortAlphabetical, TSortMethod::ESortRecent, TSortMethod::ESortMostPlayed, TSortMethod::ESortFileType, TSortMethod::ESortCustom});
#ifndef HOME_GUEST
    if (porchlight && ms().theme == TTheme::EThemeDSi) {
        if (ms().groupBy < 0) ms().groupBy = 0;
        guiPage.option("Group by", "Choose how to browse your games. Files stay in their folders.",
            Option::Int(&ms().groupBy), {"My folders", "Genre", "A to Z", "All games"}, {0, 1, 2, 3});
    }
#endif
	if (!porchlight) guiPage	// the title program's logo and what belongs to it; Porchlight has taken its place
		.option(STR_(DSIMENUPPLOGO), STR_(DESCRIPTION_DSIMENUPPLOGO_1), Option::Bool(&ms().showlogo), {STR_(SHOW), STR_(HIDE)}, {true, false})
		.option(STR_(SPLASH_JINGLE_LENGTH), STR_(DESCRIPTION_SPLASH_JINGLE_LENGTH), Option::Bool(&ms().longSplashJingle), {STR_(LONG), STR_(SHORT)}, {true, false})
		.option(STR_(ROCKET_ROBZ_LOGO), ms().macroMode ? STR_(DESCRIPTION_ROCKET_ROBZ_LOGO_MACRO) : STR_(DESCRIPTION_ROCKET_ROBZ_LOGO), Option::Bool(&ms().rocketRobzLogo), {STR_(SHOW), STR_(HIDE)}, {true, false});
	if (ms().macroMode) {
		guiPage
			.option(STR_(GBSPLASH), STR_(DESCRIPTION_GBSPLASH), Option::Int(&ms().dsiSplash), {STR_(SHOW), STR_(CUSTOM_SPLASH), STR_(HIDE)}, {(ms().dsiSplash==2 ? 2 : 1), 3, 0})
			.option(STR_(GB_SPLASH_EASTER_EGGS), STR_(DESCRIPTION_GB_SPLASH_EASTER_EGGS), Option::Bool(&ms().dsiSplashEasterEggs), {STR_(OFF), STR_(ON)}, {false, true});
	} else {
		guiPage
			.option(sys().isRegularDS() ? STR_(DSSPLASH) : STR_(DSISPLASH), sys().isRegularDS() ? STR_(DESCRIPTION_DSSPLASH) : STR_(DESCRIPTION_DSISPLASH), porchlight ? Option::Int(&ms().dsiSplash, introLogoChanged) : Option::Int(&ms().dsiSplash), {STR_(WITHOUT_HS), STR_(WITH_HS), STR_(CUSTOM_SPLASH), STR_(HIDE)}, {1, 2, 3, 0});
		// What comes at power-on, in its order: the DSi's, then Porchlight (boot.nds shows both, from the console's own card)
		if (porchlight) guiPage.option(STR_(PORCHLIGHTSPLASH), STR_(DESCRIPTION_PORCHLIGHTSPLASH), Option::Bool(&ms().porchlightSplash), {STR_(SHOW), STR_(HIDE)}, {true, false});
		guiPage
			.option(sys().isRegularDS() ? STR_(DSSPLASHAUTOSKIP) : STR_(DSISPLASHAUTOSKIP), sys().isRegularDS() ? STR_(DESCRIPTION_DSSPLASHAUTOSKIP) : STR_(DESCRIPTION_DSISPLASHAUTOSKIP), Option::Bool(&ms().dsiSplashAutoSkip, introSkipChanged), {STR_(OFF), STR_(ON)}, {false, true})
			.option(sys().isRegularDS() ? STR_(DS_SPLASH_EASTER_EGGS) : STR_(DSI_SPLASH_EASTER_EGGS), sys().isRegularDS() ? STR_(DESCRIPTION_DS_SPLASH_EASTER_EGGS) : STR_(DESCRIPTION_DSI_SPLASH_EASTER_EGGS), Option::Bool(&ms().dsiSplashEasterEggs), {STR_(OFF), STR_(ON)}, {false, true});
	}
	if (otherLook) guiPage
		.option(STR_(NINTENDOLOGOCOLOR), STR_(DESCRIPTION_NINTENDOLOGOCOLOR), Option::Int(&ms().nintendoLogoColor), {STR_(RED), STR_(BLUE), STR_(MAGENTA), STR_(GRAY)}, {1, 2, 3, 0});
	guiPage
		.option(STR_(DIRECTORIES), STR_(DESCRIPTION_DIRECTORIES_1), Option::Bool(&ms().showDirectories), {STR_(SHOW), STR_(HIDE)}, {true, false})
		.option(STR_(SHOW_HIDDEN), STR_(DESCRIPTION_SHOW_HIDDEN_1), Option::Bool(&ms().showHidden), {STR_(SHOW), STR_(HIDE)}, {true, false})
		.option(STR_(SHOW_PHOTO), STR_(DESCRIPTION_SHOW_PHOTO), Option::Bool(&ms().showPhoto), {STR_(SHOW), STR_(HIDE)}, {true, false});

	if (!otherLook) {
	} else if (dsiFeatures()) {
		guiPage.option(STR_(BOXART), STR_(DESCRIPTION_BOXART_DSI), Option::Int(&ms().showBoxArt), {STR_(NON_CACHED), STR_(CACHED), STR_(HIDE)}, {1, 2, 0});
	} else {
		guiPage.option(STR_(BOXART), STR_(DESCRIPTION_BOXART), Option::Int(&ms().showBoxArt), {STR_(SHOW), STR_(HIDE)}, {1, 0});
	}

	if (sdFound()) {
		guiPage.option(STR_(REFERSD), STR_(DESCRIPTION_REFERSD), Option::Bool(&ms().showMicroSd), {STR_(MICRO_SD_CARD), STR_(SD_CARD)}, {true, false});
	}

	guiPage.option(STR_(CLOCK_SYSTEM), STR_(DESCRIPTION_CLOCK_SYSTEM), Option::Bool(&ms().show12hrClock), {STR_(12_HOUR), STR_(24_HOUR)}, {true, false});
	if (!otherLook) {
	} else if (ms().macroMode) {
		guiPage.option(STR_(FILENAME_AS_BANNER_TEXT), STR_(DESCRIPTION_FILENAME_AS_BANNER_TEXT), Option::Int(&ms().filenameDisplay), {STR_(NO), STR_(YES)}, {0, 2});
	} else {
		guiPage.option(STR_(FILENAME_DISPLAY), STR_(DESCRIPTION_FILENAME_DISPLAY), Option::Int(&ms().filenameDisplay), {STR_(OFF), STR_(ABOVE_BANNER), STR_(REPLACE_BANNER)}, {0, 1, 2});
	}
	guiPage.option(STR_(ANIMATEDSIICONS), STR_(DESCRIPTION_ANIMATEDSIICONS_1), Option::Bool(&ms().animateDsiIcons), {STR_(ON), STR_(OFF)}, {true, false})
		.option(STR_(CUSTOMICONS), STR_(DESCRIPTION_CUSTOMICONS), Option::Bool(&ms().showCustomIcons), {STR_(ON), STR_(OFF)}, {true, false});
	if (ms().theme == TTheme::EThemeWood)
		guiPage.option(STR_(ANIM_ON_HIGHLIGHT), STR_(DESCRIPTION_AK_ANIM_ON_HIGHLIGHT), Option::Bool(&ms().ak_zoomIcons), {STR_(ZOOM), STR_(NONE)}, {true, false});
	guiPage
		.option(STR_(LOGGING), STR_(DESCRIPTION_LOGGING_TWLMENU), Option::Bool(&ms().logging), {STR_(ON), STR_(OFF)}, {true, false})
		/*.option(STR_(AK_SCROLLSPEED), STR_(DESCRIPTION_AK_SCROLLSPEED), Option::Int(&ms().ak_scrollSpeed), {STR_(FAST), STR_(MEDIUM), STR_(SLOW)},
				{TAKScrollSpeed::EScrollFast, TAKScrollSpeed::EScrollMedium, TAKScrollSpeed::EScrollSlow})*/;

	SettingsPage bootstrapPage(STR_(BOOTSTRAP_SETTINGS));

	if (!porchlight) bootstrapPage   // else the first page's "Language" is theirs too
		.option(STR_(GAMELANGUAGE),
				STR_(DESCRIPTION_GAMELANGUAGE_1),
				Option::Int((int *)&ms().gameLanguage),
				{STR_(SYSTEM),
				 "Deutsch",
				 "English",
				 "Español",
				 "Français",
				 "Italiano",
				 "中文 (简体)",
				 "日本語",
				 "한국어"},
				{TLanguage::ELangDefault,
				 TLanguage::ELangGerman,
				 TLanguage::ELangEnglish,
				 TLanguage::ELangSpanish,
				 TLanguage::ELangFrench,
				 TLanguage::ELangItalian,
				 TLanguage::ELangChineseS,
				 TLanguage::ELangJapanese,
				 TLanguage::ELangKorean})
		.option(STR_(TITLELANGUAGE),
				STR_(DESCRIPTION_TITLELANGUAGE_1),
				Option::Int((int *)&ms().titleLanguage),
				{STR_(SYSTEM),
				 "Deutsch",
				 "English",
				 "Español",
				 "Français",
				 "Italiano",
				 "日本語",},
				{TLanguage::ELangDefault,
				 TLanguage::ELangGerman,
				 TLanguage::ELangEnglish,
				 TLanguage::ELangSpanish,
				 TLanguage::ELangFrench,
				 TLanguage::ELangItalian,
				 TLanguage::ELangJapanese,});
	if (dsiFeatures()) {
		bootstrapPage
		.option(STR_(GAMEREGION),
				STR_(DESCRIPTION_GAMEREGION),
				Option::Int((int *)&ms().gameRegion),
				{STR_(SYSTEM),
				 STR_(JAPAN),
				 STR_(USA),
				 STR_(EUROPE),
				 STR_(AUSTRALIA),
				 STR_(CHINA),
				 STR_(KOREA)},
				{TRegion::ERegionDefault,
				 TRegion::ERegionJapan,
				 TRegion::ERegionUSA,
				 TRegion::ERegionEurope,
				 TRegion::ERegionAustralia,
				 TRegion::ERegionChina,
				 TRegion::ERegionKorea});
	} else {
		bootstrapPage
		.option(STR_(GAMEREGION),
				STR_(DESCRIPTION_GAMEREGION),
				Option::Int((int *)&ms().gameRegion),
				{STR_(JAPAN),
				 STR_(USA),
				 STR_(EUROPE),
				 STR_(AUSTRALIA),
				 STR_(CHINA),
				 STR_(KOREA)},
				{TRegion::ERegionJapan,
				 TRegion::ERegionUSA,
				 TRegion::ERegionEurope,
				 TRegion::ERegionAustralia,
				 TRegion::ERegionChina,
				 TRegion::ERegionKorea});
	}
	bootstrapPage
		.option(STR_(USEROMREGION),
				STR_(DESCRIPTION_USEROMREGION),
				Option::Bool(&ms().useRomRegion),
				{STR_(ON), STR_(OFF)},
				{true, false})
		.option(STR_(SAVE_LOCATION), STR_(DESCRIPTION_SAVE_LOCATION), Option::Int((int *)&ms().saveLocation, opt_save_location),
				{STR_(SAVES_FOLDER), STR_(ROM_FOLDER), STR_(TWLMENU_FOLDER)}, {TWLSettings::ESavesFolder, TWLSettings::EGamesFolder, TWLSettings::ETWLMFolder});

	// "Game Card" writes over the save on the real card in the slot. The menu asks for it no more, but other programs on the
	// card still obey it (the title program, the other menus): the line is there while it is stored, to turn it off.
	if (ms().saveRelocation == TWLSettings::ELocaOnNDSCart
	 && ((sdFound() && !settingsScfgLocked()) || (sys().isRegularDS() && (settingsGbaSlot())))) {
		bootstrapPage.option(STR_(SAVE_RELOCATION), STR_(DESCRIPTION_SAVE_RELOCATION), Option::Bool((bool *)&ms().saveRelocation), {ms().showMicroSd ? STR_(MICRO_SD_CARD) : STR_(SD_CARD), STR_(SAVE_GAME_CARD)}, {true, false}).byList();
	}

	if (dsiFeatures() && bs().b4dsMode != 0) {   // only for tests: seen when it is on, to turn it off
		bootstrapPage.option(sdFound() ? STR_(S1SD_B4DSMODE) : STR_(B4DSMODE), STR_(DESCRIPTION_B4DSMODE), Option::Int(&bs().b4dsMode), {STR_(OFF), STR_(4MB_RAM), STR_(8MB_RAM)}, {0, 1, 2});
	}

	if ((dsiFeatures() || sdFound()) && settingsFullWram()) {
		bootstrapPage.option(STR_(TWL_SPEED_FOR_COLOR_FILTERS), STR_(DESCRIPTION_TWL_SPEED_FOR_COLOR_FILTERS), Option::Bool(&ms().boostCpuForClut), {STR_(ON), STR_(OFF)}, {true, false});
	}

	if (widescreenFound) {
		bootstrapPage.option((dsiFeatures() ? STR_(ASPECTRATIO) : STR_(SD_ASPECTRATIO)),
			STR_(DESCRIPTION_ASPECTRATIO),
			Option::Bool(&ms().wideScreen),
			{STR_(WIDESCREEN), STR_(FULLSCREEN)},
			{true, false});
	}

	bootstrapPage
		.option(STR_(ESRBRATINGSCREEN), STR_(DESCRIPTION_ESRBRATINGSCREEN), Option::Bool(&ms().esrbRatingScreen), {STR_(ON), STR_(OFF)}, {true, false})
		.option(STR_(HOTKEY), STR_(DESCRIPTION_HOTKEY), Option::Nul(opt_set_hotkey), {STR_(PRESS_A)}, {0})
		.option(STR_(SCREEN_SWAP_HOTKEY), STR_(DESCRIPTION_SCREEN_SWAP_HOTKEY), Option::Nul(opt_set_screenswap_hotkey), {STR_(PRESS_A)}, {0});

	if (!sys().isRegularDS()) {
		bootstrapPage.option(STR_(SNDFREQ), STR_(DESCRIPTION_SNDFREQ_1), Option::Bool((bool *)&ms().soundFreq), {"47.61 kHz", "32.73 kHz"}, {true, false});
	}

	using TROMReadLED = BootstrapSettings::TROMReadLED;

	if ((dsiFeatures() || sdFound()) && !sys().i2cBricked() && ms().consoleModel < 2) {
		bootstrapPage
			.option((dsiFeatures() ? STR_(ROMREADLED) : STR_(SYSSD_ROMREADLED)),
				STR_(DESCRIPTION_ROMREADLED_1),
				Option::Int(&bs().romreadled),
				{STR_(NONE), STR_(WIFI), STR_(POWER), STR_(CAMERA)},
				{TROMReadLED::ELEDNone, TROMReadLED::ELEDWifi, TROMReadLED::ELEDPower, TROMReadLED::ELEDCamera});
		if (bs().dmaromreadled != TROMReadLED::ELEDSame)   // the same light as the line above, unless somebody chose another one
			bootstrapPage.option((dsiFeatures() ? STR_(DMAROMREADLED) : STR_(SD_DMAROMREADLED)),
				STR_(DESCRIPTION_DMAROMREADLED),
				Option::Int(&bs().dmaromreadled),
				{STR_(SAME_AS_REG), STR_(NONE), STR_(WIFI), STR_(POWER), STR_(CAMERA)},
				{TROMReadLED::ELEDSame, TROMReadLED::ELEDNone, TROMReadLED::ELEDWifi, TROMReadLED::ELEDPower, TROMReadLED::ELEDCamera});
		bootstrapPage
			.option((dsiFeatures() ? STR_(PRECISEVOLUMECTRL) : STR_(SYSSD_PRECISEVOLUMECTRL)),
				STR_(DESCRIPTION_PRECISEVOLUMECTRL),
				Option::Bool(&bs().preciseVolumeControl),
				{STR_(ON), STR_(OFF)},
				{true, false});
	}

	if (sdFound()) {
		if (flashcardFound()) {
			bootstrapPage
				.option(STR_(DSIWARETOSD),
					isDSiMode() ? STR_(DESCRIPTION_DSIWARETOSD) : STR_(DESCRIPTION_DSIWARETOSD_DSBIOS),
					Option::Bool(&ms().dsiWareToSD),
					{STR_(YES), STR_(NO)},
					{true, false});
		}
		bootstrapPage
			.option(sharedFound ? STR_(TWLNANDLOCATION) : STR_(PHOTOLOCATION),
				sharedFound ? STR_(DESCRIPTION_TWLNANDLOCATION) : STR_(DESCRIPTION_PHOTOLOCATION),
				Option::Bool(&bs().sdNand),
				{ms().showMicroSd ? STR_(MICRO_SD_CARD) : STR_(SD_CARD), sharedFound ? STR_(SYSTEM) : STR_(NAND)},
				{true, false});

		if (dsiFeatures() && (!isDSiMode() || (isDSiMode() && !settingsScfgLocked()))) {
			bootstrapPage.option((isDSiMode() ? STR_(FORCESLEEPPATCH) : STR_(SYSSD_FORCESLEEPPATCH)),
				STR_(DESCRIPTION_FORCESLEEPMODE),
				Option::Bool(&ms().forceSleepPatch),
				{STR_(ON), STR_(OFF)},
				{true, false});
		}

		bootstrapPage
			.option(STR_(LOAD_BOOTLOADER), STR_(DESCRIPTION_LOAD_BOOTLOADER), Option::Bool(&ms().btsrpBootloaderDirect), {STR_(DIRECT), STR_(THRU_NDS_BS)}, {true, false});
	}

	bootstrapPage
		.option(STR_(BOOTSTRAP), STR_(DESCRIPTION_BOOTSTRAP_1), Option::Bool((bool *)&ms().bootstrapFile), {STR_(NIGHTLY), STR_(RELEASE)}, {true, false}).byList()
		.option(STR_(DEBUG), STR_(DESCRIPTION_DEBUG_1), Option::Bool(&bs().debug), {STR_(ON), STR_(OFF)}, {true, false})
		.option(STR_(LOGGING), STR_(DESCRIPTION_LOGGING_1), Option::Bool(&bs().logging), {STR_(ON), STR_(OFF)}, {true, false});

	SettingsPage gbar2Page(STR_(GBARUNNER2_SETTINGS));
	if (!gbaR3Found) {
		if (flashcardFound()) {
			gbar2Page.option(sdFound() ? STR_(SLOT_1_DLDI_ACCESS) : STR_(DLDI_ACCESS), STR_(DESCRIPTION_GBAR2_DLDIACCESS), Option::Bool(&ms().gbar2DldiAccess), {"ARM7", "ARM9"}, {true, false});
		}
		gbar2Page
			.option(STR_(DS_MAIN_MEMORY_I_CACHE), STR_(DESCRIPTION_GBAR2_MAINMEMICACHE), Option::Bool(&gs().mainMemICache), {STR_(ON), STR_(OFF)}, {true, false})
			.option(STR_(WRAM_I_CACHE), STR_(DESCRIPTION_GBAR2_WRAMICACHE), Option::Bool(&gs().wramICache), {STR_(ON), STR_(OFF)}, {true, false})
			.option(STR_(BIOS_INTRO), STR_(DESCRIPTION_BIOSINTRO), Option::Bool(&gs().skipIntro), {STR_(OFF), STR_(ON)}, {true, false});
		if (!ms().macroMode) {
			gbar2Page.option(STR_(DISPLAY_SCREEN), STR_(DESCRIPTION_DISPLAY_SCREEN), Option::Bool(&gs().bottomScreenPrefered), {STR_(BOTTOM), STR_(TOP)}, {true, false});
		}
		gbar2Page
			.option(STR_(BORDER_FRAME), STR_(DESCRIPTION_BORDER_FRAME), Option::Bool(&gs().frame), {STR_(ON), STR_(OFF)}, {true, false})
			.option(STR_(CENTER_AND_MASK), STR_(DESCRIPTION_CENTERANDMASK), Option::Bool(&gs().centerMask), {STR_(ON), STR_(OFF)}, {true, false})
			.option(STR_(SIMULATE_GBA_COLORS), STR_(DESCRIPTION_GBACOLORS), Option::Bool(&gs().gbaColors), {STR_(YES), STR_(NO)}, {true, false});
	}

	SettingsPage unlaunchPage(STR_(UNLAUNCH_SETTINGS));
	if (sdFound() && ms().consoleModel == 0) {
		unlaunchPage
			.option(STR_(BACKGROUND),
				STR_(DESCRIPTION_UNLAUNCH_BG),
				Option::Nul(opt_bg_select),
				{STR_(PRESS_A)},
				{0})
			.option(STR_(LAUNCHER_PATCHES),
				STR_(DESCRIPTION_LAUNCHER_PATCHES),
				Option::Int(&ms().removeLauncherPatches),
				{STR_(OFF), STR_(FULL), STR_(DEFAULT)},
				{0, 1, 2});
	}

	SettingsPage gamesPage(STR_(GAMESAPPS_SETTINGS));
	bool gamesPageVisible = false;

	using TFCGameLoader = TWLSettings::TFCGameLoader;
	using TGbaBooter = TWLSettings::TGbaBooter;
	using TColSegaEmulator = TWLSettings::TColSegaEmulator;
	using TMegaDriveEmulator = TWLSettings::TMegaDriveEmulator;
	using TSlot1LaunchMethod = TWLSettings::TSlot1LaunchMethod;

	if (flashcardFound()) {
		if (ms().kernelUseable) {
			gamesPage.option(sdFound() ? ("S1SD: "+STR_(GAMELOADER)) : STR_(GAMELOADER), STR_(DESCRIPTION_GAMELOADER), Option::Int(&ms().fcGameLoader), {"nds-bootstrap", STR_(KERNEL), "pico"}, {TFCGameLoader::ENdsBootstrap, TFCGameLoader::EKernel, TFCGameLoader::EPicoLoader}).byList();
		} else {
			gamesPage.option(sdFound() ? ("S1SD: "+STR_(GAMELOADER)) : STR_(GAMELOADER), STR_(DESCRIPTION_GAMELOADER), Option::Int(&ms().fcGameLoader), {"nds-bootstrap", "pico"}, {TFCGameLoader::ENdsBootstrap, TFCGameLoader::EPicoLoader}).byList();
		}
		gamesPageVisible = true;
	}

	if (emulatorsInstalled) {
		gamesPage.option(STR_(COL_EMULATOR), STR_(DESCRIPTION_COL_EMULATOR), Option::Int((int *)&ms().colEmulator), {"S8DS", "ColecoDS"}, {TColSegaEmulator::EColSegaS8DS, TColSegaEmulator::EColSegaColecoDS}).byList();
		gamesPageVisible = true;
	}
	if (ms().consoleModel == 0 && sdFound() && !settingsScfgLocked()) {
		gamesPage.option(STR_(DSIWAREBOOTER), STR_(DESCRIPTION_DSIWAREBOOTER), Option::Bool((bool *)&ms().dsiWareBooter), {"nds-bootstrap", "Unlaunch"}, {true, false}).byList();
		gamesPageVisible = true;
	}
	if (sys().isRegularDS()) {
		gamesPage
			.option(STR_(GBA_BOOTER), STR_(DESCRIPTION_GBA_BOOTER), Option::Int((int *)&ms().gbaBooter), {gbaR3Found ? STR_(NATIVE_GBARUNNER3) : STR_(NATIVE_GBARUNNER2), gbaR3Found ? STR_(GBARUNNER3_ONLY) : STR_(GBARUNNER2_ONLY)}, {TGbaBooter::EGbaNativeGbar2, TGbaBooter::EGbaGbar2}).byList()
			.option(STR_(GBABORDER), STR_(DESCRIPTION_GBABORDER), Option::Nul(opt_gba_border_select), {STR_(PRESS_A)}, {0});
		gamesPageVisible = true;
	}
	if (emulatorsInstalled) {
		if (!(isDSiMode() && sdFound() && settingsScfgLocked()))
			gamesPage.option(STR_(MD_EMULATOR), STR_(DESCRIPTION_MD_EMULATOR), Option::Int((int *)&ms().mdEmulator), {"jEnesisDS", "PicoDriveTWL", STR_(HYBRID)}, {TMegaDriveEmulator::EMegaDriveJenesis, TMegaDriveEmulator::EMegaDrivePico, TMegaDriveEmulator::EMegaDriveHybrid}).byList();
		gamesPage.option(STR_(SG_EMULATOR), STR_(DESCRIPTION_SG_EMULATOR), Option::Int((int *)&ms().sgEmulator), {"S8DS", "ColecoDS"}, {TColSegaEmulator::EColSegaS8DS, TColSegaEmulator::EColSegaColecoDS}).byList();
		gamesPageVisible = true;
	}

	if (isDSiMode() && sdFound() && !settingsScfgLocked()) {
		if (emulatorsInstalled) {
			gamesPage
				.option((flashcardFound() ? STR_(SYSSD_RUNFLUBBAEMUSIN) : STR_(RUNFLUBBAEMUSIN)),
						STR_(DESCRIPTION_RUNFLUBBAEMUSIN),
						Option::Bool(&ms().smsGgInRam),
						{STR_(DS_MODE), STR_(DSI_MODE)},
						{true, false});
		}
		if (ms().consoleModel == 0) {
			gamesPage.option(STR_(SLOT1LAUNCHMETHOD), STR_(DESCRIPTION_SLOT1LAUNCHMETHOD_1), Option::Int((int *)&ms().slot1LaunchMethod), {STR_(REBOOT), STR_(DIRECT), "Unlaunch"}, {TSlot1LaunchMethod::EReboot, TSlot1LaunchMethod::EDirect, TSlot1LaunchMethod::EUnlaunch});
		} else {
			gamesPage.option(STR_(SLOT1LAUNCHMETHOD), STR_(DESCRIPTION_SLOT1LAUNCHMETHOD_1), Option::Int((int *)&ms().slot1LaunchMethod), {STR_(REBOOT), STR_(DIRECT)}, {TSlot1LaunchMethod::EReboot, TSlot1LaunchMethod::EDirect});
		}
		gamesPageVisible = true;
	}

	SettingsPage miscPage(STR_(MISC_SETTINGS));

	if (sdFound() && flashcardFound()) {
		miscPage.option(STR_(UPDATETWLMENU),
						STR_(DESCRIPTION_UPDATETWLMENU),
						Option::Nul(opt_update),
						{STR_(PRESS_A)},
						{0});
	}

	miscPage.option(STR_(SCREEN_COLOR_FILTER), STR_(DESCRIPTION_SCREEN_COLOR_FILTER), Option::Nul(opt_lut_select), {STR_(PRESS_A)}, {0});

	if (sdFound() && isDSiMode()) {
		if (!settingsScfgLocked()) {
			miscPage
				.option(STR_(SLOT1SCFGUNLOCK), STR_(DESCRIPTION_SLOT1SCFGUNLOCK), Option::Bool(&ms().slot1SCFGUnlock), {STR_(ON), STR_(OFF)}, {true, false})
				.option(STR_(SLOT1SDACCESS), STR_(DESCRIPTION_SLOT1SDACCESS), Option::Bool(&ms().slot1AccessSD), {STR_(ON), STR_(OFF)}, {true, false})
				.option(STR_(S1SDACCESS), STR_(DESCRIPTION_S1SDACCESS_1), Option::Bool(&ms().secondaryAccess), {STR_(ON), STR_(OFF)}, {true, false});
		}

		miscPage
			.option(STR_(AUTOSTARTSLOT1), STR_(DESCRIPTION_AUTOSTARTSLOT1), Option::Bool(&ms().autostartSlot1), {STR_(YES), STR_(NO)}, {true, false}).byList();
	}

	miscPage
		.option(STR_(PREVENT_ROM_DELETION), STR_(DESCRIPTION_PREVENT_ROM_DELETION_1), Option::Bool(&ms().preventDeletion), {STR_(YES), STR_(NO)}, {true, false});
	if (otherLook) miscPage
		.option(STR_(UPDATE_RECENTLY_PLAYED_LIST), STR_(DESCRIPTION_UPDATE_RECENTLY_PLAYED_LIST), Option::Bool(&ms().updateRecentlyPlayedList), {STR_(ON), STR_(OFF)}, {true, false});

	if (isDSiMode() && !sys().i2cBricked()) {
		miscPage
			.option(STR_(WIFI),
					STR_(DESCRIPTION_WIFI),
					Option::Bool(&ms().wifiLed, opt_wifiLed_toggle),
					{STR_(ON), STR_(OFF)},
					{true, false});
	}

	if (isDSiMode() && ms().consoleModel < 2) {
		if (!sys().i2cBricked()) {
			miscPage
				.option(STR_(POWERLEDCOLOR),
						STR_(DESCRIPTION_POWERLEDCOLOR),
						Option::Bool(&ms().powerLedColor, opt_powerLed_toggle),
						{STR_(PURPLE), STR_(BLUE)+"/"+STR_(RED)},
						{true, false});
		}

		if (ms().consoleModel == 0 && sdFound()) {
			miscPage
				.option(STR_(SDREMOVALDETECTION),
					STR_(DESCRIPTION_SDREMOVALDETECTION),
					Option::Bool(&ms().sdRemoveDetect),
					{STR_(ON), STR_(OFF)},
					{true, false});
		}
	}

	miscPage.option(STR_(MACROMODE),
					STR_(DESCRIPTION_MACROMODE),
					Option::Bool(&ms().macroMode),
					{STR_(ON), STR_(OFF)},
					{true, false}).tryOut(opt_macro_try);
		/*.option(STR_(BLF),
				STR_(DESCRIPTION_BLF),
				Option::Int(&ms().blfLevel),
				{STR_(OFF),
				 "Lv. 1",
				 "Lv. 2",
				 "Lv. 3",
				 "Lv. 4",
				 "Lv. 5"},
				{0,
				 1,
				 2,
				 3,
				 4,
				 5,});*/

	if (ms().limitedMode != 0 && isDSiMode() && sdFound() && !flashcardFound() && (!settingsScfgLocked() || settingsLimitedAlready())) {
		miscPage.option(STR_(LIMITEDMODE),
				STR_(DESCRIPTION_LIMITEDMODE),
				Option::Int(&ms().limitedMode),
				{STR_(OFF), STR_(GENERAL), "Memory Pit"},
				{0, 1, 2});
	}

	/* using TExploit = TWLSettings::TExploit;

	if (isDSiMode() && sdFound() && ms().consoleModel >= 2 && settingsScfgLocked()) {
		miscPage
			.option(STR_(DSIWARE_EXPLOIT),
				STR_(DESCRIPTION_DSIWARE_EXPLOIT),
				Option::Int((int *)&ms().dsiWareExploit),
				{STR_(NONE), "sudokuhax", "4swordshax", "fieldrunnerhax", "grtpwn", "ugopwn/Lenny", "UNO*pwn", "Memory Pit"},
				{TExploit::EExploitNone, TExploit::EExploitSudokuhax, TExploit::EExploit4Swordshax, TExploit::EExploitFieldrunnerhax, TExploit::EExploitGrtpwn, TExploit::EExploitUgopwn, TExploit::EExploitUnopwn, TExploit::EExploitMemoryPit});
	} */
	if (sdFound()) {
		if (ms().consoleModel < 2) {
			miscPage
				.option(STR_(SYSREGION),
					STR_(DESCRIPTION_SYSREGION_1),
					Option::Int((int *)&ms().sysRegion),
					{STR_(AUTO_HIYA_ONLY), "JPN", "USA", "EUR", "AUS", "CHN", "KOR"},
					{TRegion::ERegionDefault, TRegion::ERegionJapan, TRegion::ERegionUSA, TRegion::ERegionEurope, TRegion::ERegionAustralia, TRegion::ERegionChina, TRegion::ERegionKorea}).byList();
		} else {
			miscPage
				.option(STR_(SYSREGION),
					STR_(DESCRIPTION_SYSREGION_1),
					Option::Int((int *)&ms().sysRegion),
					{"JPN", "USA", "EUR", "AUS", "CHN", "KOR"},
					{TRegion::ERegionJapan, TRegion::ERegionUSA, TRegion::ERegionEurope, TRegion::ERegionAustralia, TRegion::ERegionChina, TRegion::ERegionKorea}).byList();
		}
	}
	if (sdFound() && ms().consoleModel < 2) {
		miscPage
			.option(STR_(LAUNCHERAPP),
				STR_(DESCRIPTION_LAUNCHERAPP),
				Option::Int(&ms().launcherApp),
				{STR_(NONE),
				"00000000.app",
				"00000001.app",
				"00000002.app",
				"00000003.app",
				"00000004.app",
				"00000005.app",
				"00000006.app",
				"00000007.app",
				"00000008.app",
				"launcher.dsi"},
				{-1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9}).byList();
	}

	if (isDSiMode() && ms().consoleModel < 2) {
		// Actions do not have to bound to an object.
		// See for exam here we have bound an option to
		// hiyaAutobootFound.

		// We are also using the changed callback to write
		// or delete the hiya autoboot file.
		// Only with hiyaCFW on the card: without its folder the line does nothing, and the file could not be made.
		if (access("sd:/hiya", F_OK) == 0)
			miscPage.option(STR_(DEFAULT_LAUNCHER), STR_(DESCRIPTION_DEFAULT_LAUNCHER_1), Option::Bool(&hiyaAutobootFound, opt_hiya_autoboot_toggle), {"Porchlight", STR_(SYSTEM_MENU)}, {true, false}).byList();
		miscPage.option(STR_(SYSTEMSETTINGS), STR_(DESCRIPTION_SYSTEMSETTINGS_1), Option::Nul(opt_reboot_system_menu), {STR_(PRESS_A)}, {0});
	}

	if (lumaFound) {
		miscPage
			.option(STR_(SET_LUMA_AUTOBOOT), STR_(DESCRIPTION_SET_LUMA_AUTOBOOT), Option::Nul(opt_set_luma_autoboot), {STR_(PRESS_A)}, {0});
	}

	if (ms().theme == TTheme::EThemeDSi) lookOption(miscPage);

	/*SettingsPage twlfirmPage(STR_(TWLFIRM_SETTINGS));
	if (isDSiMode() && ms().consoleModel >= 2) {
		twlfirmPage
			.option(STR_(SCREENSCALESIZE), STR_(DESCRIPTION_SCREENSCALESIZE), Option::Int(&ms().screenScaleSize, opt_twlFirm_changed), {"1x/1.25x", "1.5x"}, {0, 1});
	}*/

	gui()
		.addPage(guiPage)
		.addPage(bootstrapPage);
	if (!gbaR3Found)
		gui().addPage(gbar2Page);
	if (sdFound() && ms().consoleModel == 0)
		gui().addPage(unlaunchPage);
	if (gamesPageVisible)
		gui().addPage(gamesPage);
	gui().addPage(miscPage);
	if (porchlight) updatesAddPage(gui());	// the last one: one press of L away from the first

	/*if (isDSiMode() && ms().consoleModel >= 2) {
		gui().addPage(twlfirmPage);
	}*/
