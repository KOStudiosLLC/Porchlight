std::optional<Option> opt_theme_select(void)
{
	switch (ms().theme) {
	case TWLSettings::EThemeDSi:
		return Option(STR_(SKINSEL_DSI), STR_(AB_SETSKIN), Option::Str(&ms().dsi_theme), dsiThemeList);
	case TWLSettings::EThemeR4:
		return Option(STR_(SKINSEL_R4), STR_(AB_SETSKIN), Option::Str(&ms().r4_theme), r4ThemeList);
	case TWLSettings::EThemeWood:
		return Option(STR_(SKINSEL_WOOD), STR_(AB_SETSKIN), Option::Str(&ms().ak_theme), akThemeList);
	case TWLSettings::ETheme3DS:
		return Option(STR_(SKINSEL_3DS), STR_(AB_SETSKIN), Option::Str(&ms()._3ds_theme), _3dsThemeList);
	default:
		return nullopt;
	}
}

std::optional<Option> opt_lut_select(void)
{
	return Option(STR_(SCREEN_COLOR_FILTER_SELECT), STR_(AB_SETSKIN), Option::Str(&colorLutName), colorLutList);
}

std::optional<Option> opt_gba_border_select(void)
{
	return Option(STR_(BORDERSEL_GBA), STR_(AB_SETSKIN), Option::Str(&ms().gbaBorder), gbaBorderList);
}

std::optional<Option> opt_bg_select(void)
{
	return Option(STR_(BGSEL_UNLAUNCH), STR_(AB_SETSKIN), Option::Str(&ms().unlaunchBg), unlaunchBgList);
}

std::optional<Option> opt_font_select(void)
{
	return Option(STR_(FONTSEL), STR_(AB_SETSKIN), Option::Str(&ms().font), fontList);
}

// Only the place where the games look for their saves changes, no save is moved. So not with Left and Right on the page:
// A opens the three places, and what happens to the saves stands above them before anything is changed. A there keeps the
// place, B puts the old one back (settingsgui.cpp); the page shows the place, with a star once it is another one.
std::optional<Option> opt_save_location(Option::Int &)
{
	return Option(STR_(SAVE_LOCATION), STR_(DESCRIPTION_SAVE_LOCATION_CHANGE), Option::Int((int *)&ms().saveLocation),
		{STR_(SAVES_FOLDER), STR_(ROM_FOLDER), STR_(TWLMENU_FOLDER)}, {TWLSettings::ESavesFolder, TWLSettings::EGamesFolder, TWLSettings::ETWLMFolder});
}
