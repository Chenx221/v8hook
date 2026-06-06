#include "pch.h"
#include "version_proxy.h"
#include "detours/detours.h"
#include "resource.h"
#include <string>
#include <mutex>
#include <shlobj.h>

extern HINSTANCE g_hInst;

static decltype(&GetCommandLineW) Original_GetCommandLineW = GetCommandLineW;
static std::wstring g_ModifiedCmdLine;
static std::once_flag g_CmdLineInitFlag;

// H-code: HSN65001#-1C:-24@0:version.dll:hookme
// type define:
// 0: unknown/default
// 1: RPG Maker MZ (command101 Show Text)
// 2: Tyrano (tyrano.plugin.kag.tag.text.showMessage)
extern "C" __declspec(dllexport) void __stdcall hookme(const char* utf8_text, int type) {
    OutputDebugStringA("[Bridge] Text received: ");
    if (utf8_text) OutputDebugStringA(utf8_text);
    OutputDebugStringA("\n");
}

// ---------- 资源加载辅助函数 ----------

static std::string LoadResourceData(int resId) {
    HRSRC hRes = FindResource(g_hInst, MAKEINTRESOURCE(resId), L"Plugin");
    if (!hRes) {
        OutputDebugStringA(("[Plugin] FindResource failed for ID " + std::to_string(resId) + "\n").c_str());
        return "";
    }
    HGLOBAL hData = LoadResource(g_hInst, hRes);
    if (!hData) return "";
    DWORD size = SizeofResource(g_hInst, hRes);
    const char* data = static_cast<const char*>(LockResource(hData));
    return std::string(data, size);
}

// ---------- 插件文件提取 ----------

std::wstring ExtractPluginIfNeeded() {
    // 获取游戏 exe 所在目录
    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring exeDir(exePath);
    exeDir = exeDir.substr(0, exeDir.find_last_of(L"\\/") + 1);

    std::wstring v8helperDir = exeDir + L"v8helper\\";
    std::wstring manifestPath = v8helperDir + L"manifest.json";
    std::wstring contentPath = v8helperDir + L"content.js";

    // 检查插件是否已存在
    DWORD manifestAttr = GetFileAttributesW(manifestPath.c_str());
    DWORD contentAttr = GetFileAttributesW(contentPath.c_str());
    if (manifestAttr != INVALID_FILE_ATTRIBUTES && contentAttr != INVALID_FILE_ATTRIBUTES) {
        OutputDebugStringA("[Plugin] Extension already installed, skipping extraction\n");
        return v8helperDir;
    }

    // 创建 v8helper 目录
    CreateDirectoryW(v8helperDir.c_str(), nullptr);

    // 从资源中加载文件内容
    // IDR_PLUGIN1=103: content.js,  IDR_PLUGIN2=104: manifest.json
    std::string contentJs = LoadResourceData(IDR_PLUGIN1);
    std::string manifestJson = LoadResourceData(IDR_PLUGIN2);

    if (contentJs.empty() || manifestJson.empty()) {
        OutputDebugStringA("[Plugin] Failed to load plugin resources from DLL\n");
        return v8helperDir;
    }

    // 写入文件
    auto writeFile = [](const std::wstring& path, const std::string& data) -> bool {
        HANDLE hFile = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                                   CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hFile == INVALID_HANDLE_VALUE) return false;
        DWORD written = 0;
        WriteFile(hFile, data.c_str(), static_cast<DWORD>(data.size()), &written, nullptr);
        CloseHandle(hFile);
        return written == data.size();
    };

    if (!writeFile(contentPath, contentJs)) {
        OutputDebugStringA("[Plugin] Failed to write content.js\n");
    } else {
        OutputDebugStringA("[Plugin] Extracted content.js\n");
    }

    if (!writeFile(manifestPath, manifestJson)) {
        OutputDebugStringA("[Plugin] Failed to write manifest.json\n");
    } else {
        OutputDebugStringA("[Plugin] Extracted manifest.json\n");
    }

    return v8helperDir;
}

// ---------- 命令行 Hook ----------

LPWSTR WINAPI Hooked_GetCommandLineW() {
    std::call_once(g_CmdLineInitFlag, []() {
        std::wstring orig = Original_GetCommandLineW();
        if (orig.find(L"--load-extension=") == std::wstring::npos) {

            // 获取 v8helper 目录路径
            wchar_t exePath[MAX_PATH];
            GetModuleFileNameW(nullptr, exePath, MAX_PATH);
            std::wstring exeDir(exePath);
            exeDir = exeDir.substr(0, exeDir.find_last_of(L"\\/") + 1);
            std::wstring v8helperPath = exeDir + L"v8helper";

            g_ModifiedCmdLine = orig + L" --load-extension=\"" + v8helperPath + L"\"";
            OutputDebugStringA("[Proxy] Injected --load-extension into command line\n");
        } else {
            g_ModifiedCmdLine = orig;
        }
    });
    return g_ModifiedCmdLine.data();
}

bool InitializeProxy(const std::wstring& v8helperPath) {
    DetourRestoreAfterWith();
    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());
    if (DetourAttach(&(PVOID&)Original_GetCommandLineW, Hooked_GetCommandLineW) != NO_ERROR) {
        DetourTransactionAbort();
        return false;
    }
    return DetourTransactionCommit() == NO_ERROR;
}

void ShutdownProxy() {
    DetourTransactionBegin();
    DetourUpdateThread(GetCurrentThread());
    DetourDetach(&(PVOID&)Original_GetCommandLineW, Hooked_GetCommandLineW);
    DetourTransactionCommit();
}
