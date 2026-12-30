// Stable Windows x64 interface between ForgeFrameGen.Native and ForgeFrameGen.XeFG.
// No C++ ownership or exceptions cross this boundary. COM out-pointers follow COM refcount rules.
#pragma once
#include "frame_generation.h"
#include <dxgi1_4.h>

struct XeFgResourceV1 {
    ID3D12Resource* texture;
    uint32_t width, height;
};
struct XeFgInputsV1 {
    uint32_t size;
    fg::FrameParams params;
    XeFgResourceV1 depth, motion, hudless;
    uint32_t hudWanted;
};
struct XeFgCountersV1 {
    int32_t presented;
    int64_t frames, generated;
};
struct XeFgMetricsV1 { int32_t baseFpsMilli, outputFpsMilli, simToPresentUs, simToGpuUs; };
struct XeFgDelayV1 { int32_t fgUs, pcUs, fgSamples, pcSamples; };
using XeFgLogV1 = void (*)(int, const char*);
struct XeFgApiV1 {
    uint32_t size, version;
    int (*start)(const wchar_t*, IDXGIAdapter*, char*, uint32_t);
    void (*bind)(ID3D12Device*);
    int (*upgrade)(ID3D12Device*, ID3D12Device**, IDXGIFactory2**, char*, uint32_t);
    int (*createDisplay)(ID3D12CommandQueue*, HWND, const DXGI_SWAP_CHAIN_DESC1*, const DXGI_SWAP_CHAIN_FULLSCREEN_DESC*, IDXGIFactory2*, IDXGISwapChain1**, char*, uint32_t);
    void (*releaseDisplay)();
    void (*displayReleased)();
    int (*on)();
    void (*setOptions)(int, int);
    void (*marker)(int, int);
    void (*renderStart)(int);
    void (*presentMarker)(int);
    void (*leaveOut)(int);
    void (*off)(int);
    int (*use)(const XeFgInputsV1*, char*, uint32_t);
    XeFgCountersV1 (*after)();
    // Appended to version 1; old callers can keep using the original prefix.
    void (*setCap)(int);
    void (*setLimit)(int);
    XeFgMetricsV1 (*metrics)();
    XeFgDelayV1 (*delay)();
    void (*setLatencyMode)(int);
    int (*latencyMode)();
    void (*setInputStamp)(int, int64_t);
    int (*inputDelay)();
};
using XeFgGetApiV1 = const XeFgApiV1* (*)(uint32_t, XeFgLogV1);
