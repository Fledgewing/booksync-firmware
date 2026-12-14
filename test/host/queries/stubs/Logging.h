#pragma once
inline unsigned queryErrorLogs = 0;
#define LOG_ERR(...) (++queryErrorLogs)
#define LOG_INF(...) ((void)0)
#define LOG_DBG(...) ((void)0)
