// mingw-w64 has no EventToken.h; WebView2.h needs only this type from it.
#pragma once
#include <stdint.h>
typedef struct EventRegistrationToken { int64_t value; } EventRegistrationToken;
