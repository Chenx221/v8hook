#pragma once
#include <windows.h>
#include <string>

extern "C" __declspec(dllexport) void __stdcall Textractor_CDP_Bridge(const char* utf8_text);

bool InitializeProxy();
void ShutdownProxy();
