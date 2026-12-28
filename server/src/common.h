// 星野服务端公共头：平台适配、标准库引用与服务端常量声明。
#pragma once

// 星野服务端：托管网页、管理 PIN 会话，并将采集帧转换为网页地图坐标后转发。
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#pragma comment(lib, "Ws2_32.lib")
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <signal.h>
#include <limits.h>
#include <cstdint>
using SOCKET = int;
#define INVALID_SOCKET (-1)
#define closesocket close
#define MAX_PATH PATH_MAX
using DWORD = uint32_t;
using ULONGLONG = uint64_t;
[[maybe_unused]] static void Sleep(unsigned ms) { usleep((useconds_t)ms * 1000); }
#define WR_SEND_FLAGS MSG_NOSIGNAL
#endif
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <ctime>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>
#ifndef WR_SEND_FLAGS
#define WR_SEND_FLAGS 0
#endif
