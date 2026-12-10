/*
Some of this code began its life as a part of GTA V SCRIPT HOOK SDK.
http://dev-c.com
(C) Alexander Blade 2015

It is now part of the Enhanced Native Trainer project.
https://github.com/gtav-ent/GTAV-EnhancedNativeTrainer
(C) Rob Pridham and fellow contributors 2015
*/

#include "src\gamehub\gh_adapter.h"

BOOL APIENTRY DllMain(HMODULE hInstance, DWORD reason, LPVOID lpReserved){
	(void)lpReserved;
	if(reason == DLL_PROCESS_ATTACH){
		DisableThreadLibraryCalls(hInstance);
		gh_ent::SetDllModuleHandle(hInstance);
	}
	return TRUE;
}
