// 星野采集端全局状态定义。
#include "internal.h"

ScanCache g_scan;

std::atomic<bool> g_stop{ false }, g_done{ false };

HANDLE g_con = nullptr;

WORD g_conDef = 0x07;
