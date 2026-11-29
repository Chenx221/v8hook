#include "pch.h"
#include "version_proxy.h"
#include "detours/detours.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <string>
#include <mutex>

static decltype(&GetCommandLineW) Original_GetCommandLineW = GetCommandLineW;
static std::wstring g_ModifiedCmdLine;
static std::once_flag g_CmdLineInitFlag;

// H-code: HSN65001#-1C:-24@0:version.dll:hookme
// type define:
// 0: unknown/default
// 1: RPG Maker MZ (command101 Show Text)
// 2: Tyrano (tyrano.plugin.kag.tag.text.showMessage)
// 3: Visual Novel Maker (Component_TextRenderer.calculateLines)
// 4: Electron + React VN (結婚半年前の貞淑OLを、触れて囁いて7日間で堕とすNTR)
extern "C" __declspec(dllexport) void __stdcall hookme(const char* utf8_text, int type) {
    OutputDebugStringA("[Bridge] Text received: ");
    if (utf8_text) OutputDebugStringA(utf8_text);
    OutputDebugStringA("\n");
}

LPWSTR WINAPI Hooked_GetCommandLineW() {
    std::call_once(g_CmdLineInitFlag, []() {
        std::wstring orig = Original_GetCommandLineW();
        if (orig.find(L"--remote-debugging-port=") == std::wstring::npos && orig.find(L"--type") == std::wstring::npos) {
            g_ModifiedCmdLine = orig + L" --remote-debugging-port=8964 --remote-allow-origins=*";
            OutputDebugStringA("[Proxy] Injected DevTools port into command line\n");
        } else {
            g_ModifiedCmdLine = orig;
        }
    });
    return g_ModifiedCmdLine.data();
}

bool InitializeProxy() {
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
