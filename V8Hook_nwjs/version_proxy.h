#pragma once
#include <windows.h>
#include <string>

extern "C" __declspec(dllexport) void __stdcall hookme(const char* utf8_text, int type);

bool InitializeProxy();
void ShutdownProxy();
