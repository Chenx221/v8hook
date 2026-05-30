#include "pch.h"
#include "cdp_client.h"
#include "version_proxy.h"
#include <winhttp.h>
#include <sstream>
#include "resource.h"

#pragma comment(lib, "winhttp.lib")

using json = nlohmann::json;

CDPClient::CDPClient() {
}

CDPClient::~CDPClient() {
    Stop();
}

void CDPClient::Start() {
    m_running = true;
    m_worker = std::thread(&CDPClient::WorkerThread, this);
}

void CDPClient::Stop() {
    m_running = false;
    if (m_worker.joinable()) {
        m_worker.join();
    }
}

std::string CDPClient::FetchWebSocketURL() {
    HINTERNET hSession = WinHttpOpen(L"CDP Client/1.0",
                                     WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME,
                                     WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return "";

    URL_COMPONENTS urlComp = { sizeof(URL_COMPONENTS) };
    urlComp.nScheme = INTERNET_SCHEME_HTTP;
    wchar_t host[] = L"127.0.0.1";
    wchar_t path[] = L"/json";
    urlComp.lpszHostName = host;
    urlComp.nPort = 8964;
    urlComp.lpszUrlPath = path;

    HINTERNET hConnect = WinHttpConnect(hSession, urlComp.lpszHostName, urlComp.nPort, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return "";
    }

    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", urlComp.lpszUrlPath,
                                            nullptr, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES, 0);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return "";
    }

    WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    WinHttpReceiveResponse(hRequest, nullptr);

    std::string response;
    DWORD bytesRead = 0;
    char buffer[4096];
    while (WinHttpReadData(hRequest, buffer, sizeof(buffer), &bytesRead) && bytesRead > 0) {
        response.append(buffer, bytesRead);
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    try {
        auto j = json::parse(response);
        if (j.is_array() && j.size() > 0 && j[0].contains("webSocketDebuggerUrl")) {
            return j[0]["webSocketDebuggerUrl"].get<std::string>();
        }
    } catch (...) {}

    return "";
}

void CDPClient::ProcessMessage(const std::string& message) {
    try {
        auto j = json::parse(message);
        if (j.contains("method") && j["method"] == "Runtime.bindingCalled") {
            auto& params = j["params"];
            if (params["name"] == "sendToTextractor") {
                std::string payload = params["payload"].get<std::string>();
                Textractor_CDP_Bridge(payload.c_str());
            }
        }
    } catch (const std::exception& e) {
        OutputDebugStringA(("[CDP] JSON parse error: " + std::string(e.what()) + "\n").c_str());
    }
}

std::string LoadJSFromResource(int resourceId) {
    HMODULE hModule = GetModuleHandle(nullptr);
    HRSRC hRes = FindResource(hModule, MAKEINTRESOURCE(resourceId), L"JS");
    if (!hRes) return "";

    HGLOBAL hData = LoadResource(hModule, hRes);
    if (!hData) return "";

    DWORD size = SizeofResource(hModule, hRes);
    const char* data = static_cast<const char*>(LockResource(hData));

    return std::string(data, size);
}

void CDPClient::WorkerThread() {
    OutputDebugStringA("[CDP] Waiting for DevTools port...\n");
    
    std::string wsUrl;
    for (int i = 0; i < 60 && m_running; i++) {
        Sleep(1000);
        wsUrl = FetchWebSocketURL();
        if (!wsUrl.empty()) break;
    }

    if (wsUrl.empty() || !m_running) {
        OutputDebugStringA("[CDP] Failed to get WebSocket URL or stopped\n");
        return;
    }

    OutputDebugStringA(("[CDP] Connecting to: " + wsUrl + "\n").c_str());

    m_webSocket.setUrl(wsUrl);
    m_webSocket.setOnMessageCallback([this](const ix::WebSocketMessagePtr& msg) {
        if (msg->type == ix::WebSocketMessageType::Message) {
            ProcessMessage(msg->str);
        } else if (msg->type == ix::WebSocketMessageType::Error) {
            OutputDebugStringA(("[CDP] WebSocket error: " + msg->errorInfo.reason + "\n").c_str());
        }
    });

    m_webSocket.start();
    Sleep(500);

    if (!m_running) return;

    json enableCmd = { {"id", 1}, {"method", "Runtime.enable"} };
    m_webSocket.send(enableCmd.dump());

    Sleep(100);

    json bindCmd = {
        {"id", 2},
        {"method", "Runtime.addBinding"},
        {"params", {{"name", "sendToTextractor"}}}
    };
    m_webSocket.send(bindCmd.dump());

    std::string js_code = LoadJSFromResource(IDR_JS1);

    if (!js_code.empty()) {
        json evalCmd = {
            {"id", 3},
            {"method", "Runtime.evaluate"},
            {"params", {
                {"expression", js_code},
                {"awaitPromise", false}
            }}
        };

        m_webSocket.send(evalCmd.dump());

        OutputDebugStringA("[CDP] Bridge established\n");
    }

    while (m_running) {
        Sleep(1000);
    }

    m_webSocket.stop();
}
