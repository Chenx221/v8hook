#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include <thread>
#include <atomic>
#include <ixwebsocket/IXWebSocket.h>
#include <nlohmann/json.hpp>

class CDPClient {
public:
    CDPClient();
    ~CDPClient();
    void Start();
    void Stop();

private:
    void WorkerThread();
    std::string FetchWebSocketURL();
    void ProcessMessage(const std::string& message);

    std::atomic<bool> m_running{ false };
    std::thread m_worker;
    ix::WebSocket m_webSocket;
};