#include "pch.h"
#include "ws_server.h"
#include "version_proxy.h"
#include <ixwebsocket/IXNetSystem.h>

WsServer::WsServer(int port) : m_port(port) {}

WsServer::~WsServer() {
    Stop();
}

void WsServer::Start() {
    m_running = true;
    m_thread = std::thread(&WsServer::ServerThread, this);
}

void WsServer::Stop() {
    m_running = false;
    if (m_server) {
        m_server->stop();
    }
    if (m_thread.joinable()) {
        m_thread.join();
    }
}

void WsServer::ServerThread() {
    // 初始化 Windows Socket（ixwebsocket 必需）
    ix::initNetSystem();

    m_server = std::make_unique<ix::WebSocketServer>(m_port, "127.0.0.1");

    m_server->setOnClientMessageCallback(
        [](std::shared_ptr<ix::ConnectionState> /*state*/,
           ix::WebSocket& /*ws*/,
           const ix::WebSocketMessagePtr& msg) {
            if (msg->type == ix::WebSocketMessageType::Message) {
                try {
                    auto j = nlohmann::json::parse(msg->str);
                    std::string text = j.value("text", "");
                    int type = j.value("type", 0);
                    if (!text.empty()) {
                        hookme(text.c_str(), type);
                    }
                } catch (...) {
                    // fallback: treat raw message as text
                    if (!msg->str.empty()) {
                        hookme(msg->str.c_str(), 0);
                    }
                }
            } else if (msg->type == ix::WebSocketMessageType::Error) {
                OutputDebugStringA(("[WS] Error: " + msg->errorInfo.reason + "\n").c_str());
            } else if (msg->type == ix::WebSocketMessageType::Open) {
                OutputDebugStringA("[WS] Client connected\n");
            } else if (msg->type == ix::WebSocketMessageType::Close) {
                OutputDebugStringA("[WS] Client disconnected\n");
            }
        });

    auto res = m_server->listen();
    if (!res.first) {
        OutputDebugStringA(("[WS] Failed to listen: " + res.second + "\n").c_str());
        ix::uninitNetSystem();
        return;
    }

    OutputDebugStringA(("[WS] Server listening on ws://127.0.0.1:" + std::to_string(m_port) + "\n").c_str());

    m_server->start();
    m_server->wait();

    m_server->stop();
    m_server.reset();

    ix::uninitNetSystem();
}
