/*
Part of the Enhanced Native Trainer project.
https://github.com/gtav-ent/GTAV-EnhancedNativeTrainer
(C) Rob Pridham and fellow contributors 2015
*/

#include <fstream>
#include <sstream>
#include <time.h>
#include <iostream>
#include <windows.h>

#include "debuglog.h"
#include "../utils.h"
#include "../gamehub/gh_adapter.h"

#define DTTMFMT "%Y-%m-%d %H:%M:%S "
#define DTTMSZ 21

// Resolve log file to the GameHub writeback path `ent.log` in game_dir
// (falling back to mod userdata_dir or module directory if needed).
static std::string GetLogFilePath(){
	std::string gameDir = gh_ent::GetGameDir();
	if (!gameDir.empty()) {
		return gameDir + "ent.log";
	}
	const std::string& userData = gh_ent::GetUserdataDir();
	if (!userData.empty()) {
		return userData + "\\ent.log";
	}
	return GetCurrentModulePath() + "ent.log";
}

void clear_log_file(){
	remove(GetLogFilePath().c_str());
}

static char *getDtTm(char *buff){
	time_t t = time(0);
	strftime(buff, DTTMSZ, DTTMFMT, localtime(&t));
	return buff;
}

void write_text_to_log_file(const std::string &text){
	//if(!DEBUG_LOG_ENABLED){
	//	return;
	//}

	char tbuff[DTTMSZ];
	std::ofstream log_file(GetLogFilePath(), std::ios_base::out | std::ios_base::app);
	log_file << getDtTm(tbuff) << text << std::endl;
	log_file.close();
}
