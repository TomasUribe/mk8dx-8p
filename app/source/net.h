/* One HTTPS download into memory (libcurl; on the console with the system's own TLS and certificates). */
#pragma once
#include <stdbool.h>
#include <stddef.h>
typedef struct { volatile size_t got; volatile bool stop; } NetProgress;
bool net_get(const char* url, size_t limit, char** data, size_t* n, NetProgress* p);   /* data: malloc'd */
