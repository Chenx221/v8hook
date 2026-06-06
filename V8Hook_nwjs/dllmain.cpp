#include "pch.h"
#include <windows.h>
#include "version_proxy.h"
#include "ws_server.h"

#pragma comment(linker, "/export:GetFileVersionInfoA=C:\\Windows\\System32\\version.GetFileVersionInfoA,@1")
#pragma comment(linker, "/export:GetFileVersionInfoByHandle=C:\\Windows\\System32\\version.GetFileVersionInfoByHandle,@2")
#pragma comment(linker, "/export:GetFileVersionInfoExA=C:\\Windows\\System32\\version.GetFileVersionInfoExA,@3")
#pragma comment(linker, "/export:GetFileVersionInfoExW=C:\\Windows\\System32\\version.GetFileVersionInfoExW,@4")
#pragma comment(linker, "/export:GetFileVersionInfoSizeA=C:\\Windows\\System32\\version.GetFileVersionInfoSizeA,@5")
#pragma comment(linker, "/export:GetFileVersionInfoSizeExA=C:\\Windows\\System32\\version.GetFileVersionInfoSizeExA,@6")
#pragma comment(linker, "/export:GetFileVersionInfoSizeExW=C:\\Windows\\System32\\version.GetFileVersionInfoSizeExW,@7")
#pragma comment(linker, "/export:GetFileVersionInfoSizeW=C:\\Windows\\System32\\version.GetFileVersionInfoSizeW,@8")
#pragma comment(linker, "/export:GetFileVersionInfoW=C:\\Windows\\System32\\version.GetFileVersionInfoW,@9")
#pragma comment(linker, "/export:GetFileVersionInfoA=C:\\Windows\\System32\\version.GetFileVersionInfoA,@1")
#pragma comment(linker, "/export:VerFindFileA=C:\\Windows\\System32\\version.VerFindFileA,@10")
#pragma comment(linker, "/export:VerFindFileW=C:\\Windows\\System32\\version.VerFindFileW,@11")
#pragma comment(linker, "/export:VerInstallFileA=C:\\Windows\\System32\\version.VerInstallFileA,@12")
#pragma comment(linker, "/export:VerInstallFileW=C:\\Windows\\System32\\version.VerInstallFileW,@13")
#pragma comment(linker, "/export:VerLanguageNameA=C:\\Windows\\System32\\version.VerLanguageNameA,@14")
#pragma comment(linker, "/export:VerLanguageNameW=C:\\Windows\\System32\\version.VerLanguageNameW,@15")
#pragma comment(linker, "/export:VerQueryValueA=C:\\Windows\\System32\\version.VerQueryValueA,@16")
#pragma comment(linker, "/export:VerQueryValueW=C:\\Windows\\System32\\version.VerQueryValueW,@17")

static WsServer* g_WsServer = nullptr;
HINSTANCE g_hInst = NULL;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved) {
    switch (ul_reason_for_call) {
    case DLL_PROCESS_ATTACH: {
        g_hInst = hModule;
        DisableThreadLibraryCalls(hModule);

        LPWSTR lpCmd = GetCommandLineW();
        if (lpCmd && wcsstr(lpCmd, L"--type") == nullptr) {
            // 主进程：提取插件 + 注入命令行 + 启动 WS 服务端
            std::wstring v8helperPath = ExtractPluginIfNeeded();
            if (InitializeProxy(v8helperPath)) {
                OutputDebugStringA("[Main] Command line hook installed, starting WebSocket server\n");
            }
            g_WsServer = new WsServer(8960);
            g_WsServer->Start();
        }
        else {
            // 子进程：只安装 hook（转发 version.dll 导出）
            InitializeProxy(L"");
            OutputDebugStringA("[Sub-Process] Hook installed\n");
        }
        break;
    }

    case DLL_PROCESS_DETACH: {
        if (g_WsServer) {
            g_WsServer->Stop();
            delete g_WsServer;
            g_WsServer = nullptr;
        }
        ShutdownProxy();
        break;
    }

    default:
        break;
    }
    return TRUE;
}