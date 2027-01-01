/*
Part of the Enhanced Native Trainer project.
https://github.com/gtav-ent/GTAV-EnhancedNativeTrainer
*/

#include "translation.h"
#include "../utils.h"
#include "../debug/debuglog.h"
#include "../gamehub/gh_adapter.h"
#include "../../inc/natives.h"

#include <fstream>
#include <sstream>
#include <map>
#include <vector>
#include <cctype>

// std::map (not unordered_map) so both in-memory iteration and the file we write out are
// naturally sorted by key - keeps translation.ini's grouping deterministic.
static std::map<std::string, std::string> translations;
static std::string translation_ini_path;
static bool any_new_key_since_load = false;
static bool using_bundled_translation = false;
static bool chinese_translation_active = false;

static bool contains_non_ascii(const std::string& s){
	for(unsigned char c : s){
		if(c >= 0x80) return true;
	}
	return false;
}

static std::string trim(const std::string& s){
	size_t start = s.find_first_not_of(" \t\r\n");
	if(start == std::string::npos) return "";
	size_t end = s.find_last_not_of(" \t\r\n");
	return s.substr(start, end - start + 1);
}

static std::string strip_line_endings(const std::string& s){
	size_t end = s.find_last_not_of("\r\n");
	if(end == std::string::npos) return "";
	return s.substr(0, end + 1);
}

// Strips a leading UTF-8 BOM (EF BB BF), which text editors like Notepad add by default.
static void strip_utf8_bom(std::string& text){
	if(text.size() >= 3 && (unsigned char) text[0] == 0xEF && (unsigned char) text[1] == 0xBB && (unsigned char) text[2] == 0xBF){
		text.erase(0, 3);
	}
}

// GTA V LOCALIZATION::GET_CURRENT_LANGUAGE(): 9 = Chinese Traditional, 12 = Chinese Simplified.
static bool is_game_language_chinese(){
	int lang = LOCALIZATION::GET_CURRENT_LANGUAGE();
	return lang == 9 || lang == 12;
}

static bool load_ini_file(const std::string& path, int& loadedOut){
	std::ifstream file(path, std::ios::binary);
	if(!file){
		return false;
	}

	std::stringstream buffer;
	buffer << file.rdbuf();
	file.close();

	std::string contents = buffer.str();
	strip_utf8_bom(contents);

	std::istringstream stream(contents);
	int loaded = 0;
	for(std::string line; std::getline(stream, line); ){
		std::string stripped = strip_line_endings(line);
		std::string trimmed = trim(stripped);
		if(trimmed.empty() || trimmed[0] == ';' || trimmed[0] == '#' || trimmed[0] == '[') continue;

		size_t eq = stripped.find('=');
		if(eq == std::string::npos) continue;

		std::string key = trim(stripped.substr(0, eq));
		std::string value = stripped.substr(eq + 1);
		if(key.empty()) continue;

		translations[key] = value;
		loaded++;
	}

	loadedOut = loaded;
	return true;
}

// A key's section is the part before its first '.', e.g. "VehicleMenu.Repair" -> "VehicleMenu".
static std::string section_of(const std::string& key){
	size_t dot = key.find('.');
	return dot == std::string::npos ? key : key.substr(0, dot);
}

// "VehicleMenu" -> "Vehicle Menu" - just for a readable section banner in the file.
static std::string prettify_section(const std::string& section){
	std::string out;
	for(size_t i = 0; i < section.size(); i++){
		if(i > 0 && isupper((unsigned char) section[i]) && !isupper((unsigned char) section[i - 1])){
			out += ' ';
		}
		out += section[i];
	}
	return out;
}

void load_translations(){
	translations.clear();
	any_new_key_since_load = false;
	using_bundled_translation = false;
	chinese_translation_active = false;

	std::string gameDir = gh_ent::GetGameDir();
	std::string modDir = gh_ent::GetModDir();
	std::string moduleDir = GetCurrentModulePath();

	translation_ini_path = (!gameDir.empty() ? gameDir : moduleDir) + "Enhanced Native Trainer\\translation.ini";

	// 1. User custom translation.ini always takes highest priority.
	std::vector<std::string> userCandidates;
	if(!gameDir.empty()){
		userCandidates.push_back(gameDir + "Enhanced Native Trainer\\translation.ini");
	}
	if(!moduleDir.empty()){
		userCandidates.push_back(moduleDir + "Enhanced Native Trainer\\translation.ini");
	}

	int loaded = 0;
	for(const auto& candidate : userCandidates){
		if(load_ini_file(candidate, loaded)){
			translation_ini_path = candidate;
			if(is_game_language_chinese()){
				for(const auto& entry : translations){
					if(contains_non_ascii(entry.second)){
						chinese_translation_active = true;
						break;
					}
				}
			}
			write_text_to_log_file("translation.ini loaded from " + candidate + ": " + std::to_string(loaded) + " entries");
			return;
		}
	}

	// 2. When GTA V is running in Simplified/Traditional Chinese, automatically load bundled translation_zh.ini.
	//    When GTA V is in English/other locales, stay on English defaults so native GTA V fonts never draw boxes.
	if(is_game_language_chinese()){
		std::vector<std::string> zhCandidates;
		if(!gameDir.empty()){
			zhCandidates.push_back(gameDir + "Enhanced Native Trainer\\translation_zh.ini");
		}
		if(!modDir.empty()){
			zhCandidates.push_back(modDir + "\\translation_zh.ini");
			zhCandidates.push_back(modDir + "\\Enhanced Native Trainer\\translation_zh.ini");
		}
		if(!moduleDir.empty()){
			zhCandidates.push_back(moduleDir + "translation_zh.ini");
			zhCandidates.push_back(moduleDir + "Enhanced Native Trainer\\translation_zh.ini");
		}

		for(const auto& candidate : zhCandidates){
			if(load_ini_file(candidate, loaded)){
				using_bundled_translation = true;
				chinese_translation_active = true;
				write_text_to_log_file("Bundled Chinese translation loaded from " + candidate + ": " + std::to_string(loaded) + " entries");
				return;
			}
		}
	}

	write_text_to_log_file("translation.ini not found. Using English defaults; it will be created as translatable text is used.");
}

// Rewrites translation.ini from the in-memory table, grouped into "; ===== Section =====" banners
// by each key's section (the part before its first '.'), sections and keys both sorted
// alphabetically. Existing translated (or intentionally-blanked) values are preserved exactly -
// this only ever adds newly-discovered keys, never changes a value the user already set.
static void save_translations(){
	if(using_bundled_translation) return;

	std::ofstream file(translation_ini_path, std::ios::binary | std::ios::trunc);
	if(!file) return;

	file << "; Enhanced Native Trainer translations.\r\n"
	        "; Edit the text after each '=' to translate it. Leave a line blank (or delete it) to\r\n"
	        "; fall back to the English text shown here. Save this file as UTF-8.\r\n"
	        "; See translation.md in the project repository for more details.\r\n";

	std::string currentSection;
	bool first = true;
	for(auto& entry : translations){
		std::string section = section_of(entry.first);
		if(section != currentSection){
			currentSection = section;
			file << "\r\n; ===== " << prettify_section(section) << " =====\r\n";
			first = false;
		}
		file << entry.first << "=" << entry.second << "\r\n";
	}
	(void) first;
}

std::string tr(const std::string& key, const std::string& englishDefault){
	auto it = translations.find(key);
	if(it != translations.end()){
		if(!it->second.empty()){
			return it->second;
		}
		// Present but blank - fall back to English without rewriting the file.
		return englishDefault;
	}

	// Never seen this key before - register it so translation.ini is self-documenting.
	translations.emplace(key, englishDefault);
	save_translations();
	return englishDefault;
}

bool is_chinese_translation_active(){
	return chinese_translation_active;
}

int resolve_safe_text_font(int font){
	if(chinese_translation_active && font != 0){
		return 0;
	}
	return font;
}
