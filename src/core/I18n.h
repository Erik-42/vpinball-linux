// license:GPLv3+

#pragma once

#include <string>

// Localization of the live editor interface.
//
// Labels are declared with their English text (also used as a big readable key), for example:
//    ImGui::MenuItem(Tr("Manage Plugins..."))
//    ImGui::MenuItem(TrIcon(ICON_LC_BOX, "Manage Plugins...").c_str())
// A label without a translation entry is displayed in English, so wrapping a new string never
// breaks the interface: it just stays untranslated until an entry is added to the table in
// I18n.cpp.
namespace VPX::I18n
{

enum class Language : int
{
   English = 0,
   French = 1,
   Spanish = 2,
   Russian = 3,
   Chinese = 4,
   Japanese = 5,
};

inline constexpr int LanguageCount = 6;

// Language currently in use (loaded from the settings on first use)
Language GetLanguage();
// Switch language and store the choice in the application settings
void SetLanguage(Language language);
// Reload the language from the application settings (called when the editor opens)
void LoadFromSettings();

// Native name of the language, for the language selector ("Français", "Русский", ...)
const char *LanguageName(Language language);
// Two letter code, used for logs and font selection ("en", "fr", "ru", ...)
const char *LanguageCode(Language language);
// True for the languages needing CJK glyphs (not covered by the built-in font)
bool NeedsCJK(Language language);

// Translate an English label; unknown labels are returned unchanged
const char *Tr(const char *english);
// Translated label prefixed with an icon glyph
std::string TrIcon(const char *icon, const char *english);
// Translated label with a stable ImGui id ("Traduit###id"), so window ids survive language changes
std::string TrId(const char *english, const char *id);

}
