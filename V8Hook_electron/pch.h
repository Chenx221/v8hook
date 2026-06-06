#ifndef PCH_H
#define PCH_H

// add headers that you want to pre-compile here
#include "framework.h"
#include "detours/detours.h"
#include "nlohmann/json.hpp"
#include "ixwebsocket/IXWebSocket.h"

#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "Ws2_32.lib")

#endif //PCH_H
