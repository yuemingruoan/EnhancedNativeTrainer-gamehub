/*
Part of the Enhanced Native Trainer project.
https://github.com/gtav-ent/GTAV-EnhancedNativeTrainer
*/

#pragma once

#include <string>

/**
Load user-supplied translations from "Enhanced Native Trainer\translation.ini".
If the file does not exist, tr() simply returns English defaults for everything.
*/
void load_translations();

/**
Look up a translated string by label.

Returns the value from translation.ini for `key` if present and non-empty;
otherwise returns `englishDefault`. The first time a given `key` is seen,
it is written out to translation.ini as `key=englishDefault` so the file
is self-populating - a translator can open it and see every label paired
with its English text, ready to edit.
*/
std::string tr(const std::string& key, const std::string& englishDefault);

/**
Returns true when Chinese translation is active (bundled translation_zh.ini loaded,
or a custom user translation.ini containing non-ASCII text on a Chinese GTA V locale).
*/
bool is_chinese_translation_active();

/**
Maps GTA V HUD font IDs to CJK-safe font 0 (ChaletLondon) when Chinese text is active.
In GTA V Chinese locales, font 4 (ChaletComprime) and other non-0 fonts lack CJK glyphs.
*/
int resolve_safe_text_font(int font);
