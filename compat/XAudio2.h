/* mingw's xaudio2.h stops short of XAUDIO2_DEVICE_DETAILS (used by GetDeviceDetails), which the
 * engine's device enumeration needs. Definition taken from the XAudio2 2.7 (DirectX SDK June 2010)
 * layout, which is what this decompilation targets. */
#pragma once
#include <xaudio2.h>

#ifndef XAUDIO2_DEVICE_DETAILS_DEFINED
#define XAUDIO2_DEVICE_DETAILS_DEFINED
/* The DirectX SDK spells the processor enum XAUDIO2_WINDOWS_PROCESSOR_SPECIFIER; mingw calls it
 * XAUDIO2_PROCESSOR with the same values. Alias it so the engine's XAudio2Create declaration matches. */
typedef XAUDIO2_PROCESSOR XAUDIO2_WINDOWS_PROCESSOR_SPECIFIER;

typedef struct XAUDIO2_DEVICE_DETAILS
{
    WCHAR                  DisplayName[256];
    WCHAR                  DeviceID[256];
    XAUDIO2_DEVICE_ROLE    Role;
    WAVEFORMATEXTENSIBLE   OutputFormat;
} XAUDIO2_DEVICE_DETAILS;
#endif

/* XAudio2 2.7 (the DirectX SDK this decompilation targets) enumerated devices on IXAudio2 itself;
 * 2.8 moved that to the MMDevice APIs and mingw only ships the 2.8 header. For the Wine/Proton build we
 * present a single default device, which is what Wine's XAudio2 exposes anyway (see LINUX-PORT.md). */
static inline HRESULT XA2_GetDeviceCount(IXAudio2 *xa2, UINT32 *count)
{
    (void)xa2;
    if (!count) return E_POINTER;
    *count = 1;
    return S_OK;
}

static inline HRESULT XA2_GetDeviceDetails(IXAudio2 *xa2, UINT32 index, XAUDIO2_DEVICE_DETAILS *details)
{
    (void)xa2; (void)index;
    if (!details) return E_POINTER;
    ZeroMemory(details, sizeof(*details));
    wcscpy(details->DisplayName, L"Default Audio Device");
    wcscpy(details->DeviceID, L"{00000000-0000-0000-0000-000000000000}");
    details->Role = GlobalDefaultDevice;
    details->OutputFormat.Format.wFormatTag      = WAVE_FORMAT_EXTENSIBLE;
    details->OutputFormat.Format.nChannels       = 2;
    details->OutputFormat.Format.nSamplesPerSec  = 48000;
    details->OutputFormat.Format.wBitsPerSample  = 16;
    details->OutputFormat.Format.nBlockAlign     = 4;
    details->OutputFormat.Format.nAvgBytesPerSec = 48000 * 4;
    details->OutputFormat.Format.cbSize          = sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX);
    details->OutputFormat.Samples.wValidBitsPerSample = 16;
    details->OutputFormat.dwChannelMask          = SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT;
    return S_OK;
}
