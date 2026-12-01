#ifndef LD_DEBUG_H
#define LD_DEBUG_H

#include <stdarg.h>

#define DATA_PATH "ux0:data/leveldevil"
#define LOG_PATH  "ux0:data/leveldevil/debug.log"

void dbg_init(void);
void dbg_close(void);
void dbg_log(const char *fmt, ...);
void dbg_vlog(const char *fmt, va_list ap);

#endif
