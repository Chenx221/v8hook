#include "pch.h"
#include "cdp_client.h"
#include "version_proxy.h"
#include <winhttp.h>
#include <sstream>
#include "resource.h"

#pragma comment(lib, "winhttp.lib")

extern HINSTANCE g_hInst;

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
        if (!j.is_array()) return "";

        std::string bestWsUrl;
        int bestPriority = 0;

        for (const auto& item : j) {
            if (!item.contains("webSocketDebuggerUrl")) continue;
            std::string wsUrl = item["webSocketDebuggerUrl"];
            std::string type = item.value("type", "");
            std::string url = item.value("url", "");
            std::string title = item.value("title", "");

            if (url.find("devtools://") == 0 ||
                title.find("DevTools") != std::string::npos ||
                title.find("Developer Tools") != std::string::npos) {
                continue;
            }

            int priority = 0;
            if (type == "page") {
                priority = 2;
            }
            else if (type == "background_page" || url.find("background_page") != std::string::npos) {
                priority = -1;
            }
            else {
                priority = 1;
            }

            if (priority > bestPriority) {
                bestPriority = priority;
                bestWsUrl = wsUrl;
            }
        }

        if (!bestWsUrl.empty()) {
            OutputDebugStringA(("[CDP] Selected page WebSocket URL: " + bestWsUrl + "\n").c_str());
            return bestWsUrl;
        }

        if (j.size() > 0 && j[0].contains("webSocketDebuggerUrl")) {
            return j[0]["webSocketDebuggerUrl"].get<std::string>();
        }

    }
    catch (...) {}

    return "";
}

void CDPClient::ProcessMessage(const std::string& message) {
    try {
        auto j = json::parse(message);

        if (j.contains("error")) {
            std::string errMsg = "[CDP Error] Code: " + std::to_string(j["error"].value("code", 0))
                + ", Msg: " + j["error"].value("message", "") + "\n";
            OutputDebugStringA(errMsg.c_str());
            return;
        }

        if (j.contains("id")) {
            int id = j["id"].get<int>();
            std::string successLog = "[CDP Response] Command id " + std::to_string(id) + " executed successfully.\n";
            OutputDebugStringA(successLog.c_str());

            if (id == 5 && j.contains("result") && j["result"].contains("exceptionDetails")) {
                std::string jsErr = j["result"]["exceptionDetails"]["exception"].value("description", "Unknown JS Error");
                OutputDebugStringA(("[CDP JS Error] " + jsErr + "\n").c_str());
            }
            return;
        }

        if (j.value("method", "") == "Runtime.bindingCalled") {
            auto& params = j["params"];
            if (params["name"] == "sendToTextractor") {
                std::string payload = params["payload"];

                try
                {
                    auto data = json::parse(payload);
                    std::string text =
                        data.value("text", "");
                    int type =
                        data.value("type", 0);
                    hookme(text.c_str(), type);
                }
                catch (...)
                {
                    hookme(payload.c_str(), 0);
                }
            }
        }
    }
    catch (const std::exception& e) {
        OutputDebugStringA(("[CDP] JSON parse error: " + std::string(e.what()) + "\n").c_str());
    }
}

std::string LoadJSFromResource(int resourceId) {
    HRSRC hRes = FindResource(g_hInst, MAKEINTRESOURCE(resourceId), L"JS");
    if (!hRes) return "";

    HGLOBAL hData = LoadResource(g_hInst, hRes);
    if (!hData) return "";

    DWORD size = SizeofResource(g_hInst, hRes);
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

    if (!m_running) {
		OutputDebugStringA("[CDP] Stopped before initialization\n");
        return;
    }

    json enableCmd = { {"id", 1}, {"method", "Runtime.enable"} };
    m_webSocket.send(enableCmd.dump());

    Sleep(100);

    json bindCmd = {
        {"id", 2},
        {"method", "Runtime.addBinding"},
        {"params", {{"name", "sendToTextractor"}}}
    };
    m_webSocket.send(bindCmd.dump());

    json enablePageCmd = { {"id", 3}, {"method", "Page.enable"} };
    m_webSocket.send(enablePageCmd.dump());
    Sleep(100);

    // 尝试从 DLL 同目录加载 inject.js，不存在则回退到内嵌资源
    std::string js_code;
    wchar_t dllPath[MAX_PATH];
    if (GetModuleFileNameW(g_hInst, dllPath, MAX_PATH)) {
        std::wstring dir(dllPath);
        auto pos = dir.find_last_of(L"\\/");
        if (pos != std::wstring::npos) {
            dir = dir.substr(0, pos + 1) + L"inject.js";
            FILE* f = nullptr;
            if (_wfopen_s(&f, dir.c_str(), L"rb") == 0 && f) {
                fseek(f, 0, SEEK_END);
                long len = ftell(f);
                fseek(f, 0, SEEK_SET);
                if (len > 0) {
                    js_code.resize(len);
                    fread(&js_code[0], 1, len, f);
                }
                fclose(f);
                OutputDebugStringA("[CDP] Loaded external inject.js\n");
            }
        }
    }
    if (js_code.empty()) {
        js_code = LoadJSFromResource(IDR_JS1);
        if (!js_code.empty())
            OutputDebugStringA("[CDP] Loaded embedded JS from resource\n");
    }

    if (!js_code.empty()) {
        json persistScriptCmd = {
            {"id", 4},
            {"method", "Page.addScriptToEvaluateOnNewDocument"},
            {"params", {
                {"source", js_code}
            }}
        };
        m_webSocket.send(persistScriptCmd.dump());
        OutputDebugStringA("[CDP] Persistent script registered on NewDocument\n");

        json evalCmd = {
            {"id", 5},
            {"method", "Runtime.evaluate"},
            {"params", {
                {"expression", js_code},
                {"awaitPromise", false}
            }}
        };
        m_webSocket.send(evalCmd.dump());
        OutputDebugStringA("[CDP] Initial script evaluated\n");
    }else 
		OutputDebugStringA("[CDP] Failed to load JS from resource\n");

    while (m_running) {
        Sleep(1000);
    }

    m_webSocket.stop();
}
