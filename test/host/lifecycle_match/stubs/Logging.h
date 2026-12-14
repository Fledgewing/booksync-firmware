#pragma once
inline unsigned matchErrorLogs = 0;
inline unsigned matchInfoLogs = 0;
#define LOG_ERR(...) (++matchErrorLogs)
#define LOG_INF(...) (++matchInfoLogs)
#define LOG_DBG(...) ((void)0)
