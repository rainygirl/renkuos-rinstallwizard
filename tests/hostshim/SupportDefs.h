// Host stand-in for the few Haiku types HttpClient.cpp uses, so that
// tests/http_resume_test.cpp runs it on a development host.
#ifndef RIW_HOSTSHIM_SUPPORT_DEFS_H
#define RIW_HOSTSHIM_SUPPORT_DEFS_H

#include <errno.h>
#include <stdint.h>
#include <sys/socket.h>
#include <sys/types.h>

typedef int32_t status_t;
typedef int64_t bigtime_t;
typedef int32_t int32;
typedef uint16_t uint16;

#define B_OK 0
#define B_ERROR (-1)
#define B_TIMED_OUT ETIMEDOUT
#define B_WOULD_BLOCK EWOULDBLOCK

#endif
