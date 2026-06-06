#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include <thread>
#include <atomic>
#include <memory>
#include <ixwebsocket/IXWebSocketServer.h>

class WsServer {
public:
    WsServer(int port = 8960);
    ~WsServer();
    void Start();
    void Stop();

private:
    void ServerThread();

    int m_port;
    std::atomic<bool> m_running{false};
    std::thread m_thread;
    std::unique_ptr<ix::WebSocketServer> m_server;
};
