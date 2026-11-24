/* DirectX SDK's dxerr.h: error-code to string helpers. Not needed for anything but diagnostics, so
 * these return the numeric code rather than the SDK's formatted text. */
#pragma once
#include <windows.h>

static inline const char *DXGetErrorStringA(HRESULT hr)
{
    static char buf[32];
    wsprintfA(buf, "0x%08X", (unsigned)hr);
    return buf;
}

static inline const char *DXGetErrorDescriptionA(HRESULT)
{
    return "DirectX error (dxerr shim: descriptions unavailable)";
}

#define DXGetErrorString DXGetErrorStringA
#define DXGetErrorDescription DXGetErrorDescriptionA
