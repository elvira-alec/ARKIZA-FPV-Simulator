// mbedTLS mutexes on Windows: a critical section, registered by setupMutexes() in net.cpp.
#pragma once
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
typedef struct mbedtls_threading_mutex_t {
  CRITICAL_SECTION cs;
  int valid;
} mbedtls_threading_mutex_t;
