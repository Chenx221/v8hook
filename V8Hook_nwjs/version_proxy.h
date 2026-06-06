#pragma once
#include <windows.h>
#include <string>

extern "C" __declspec(dllexport) void __stdcall hookme(const char* utf8_text, int type);

// 从资源中提取插件文件到 <exe_dir>\v8helper\ 目录（如不存在）
// 返回 v8helper 目录的完整路径
std::wstring ExtractPluginIfNeeded();

bool InitializeProxy(const std::wstring& v8helperPath);
void ShutdownProxy();
