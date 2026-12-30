// XeFG extension DLL. Translates the public ABI to its private backend implementation.
#include "xefg_extension_api.h"
#include "frame_generation_backend.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace {
XeFgLogV1 logCallback = nullptr;
void Error(char* out, uint32_t capacity, const char* message)
{
    if (out && capacity) std::snprintf(out, capacity, "%s", message);
}
template<class Function> int Guard(char* error, uint32_t capacity, Function function) noexcept
{
    try { function(); return 1; }
    catch (const std::exception& e) { Error(error, capacity, e.what()); }
    catch (...) { Error(error, capacity, "unknown XeFG error"); }
    return 0;
}
Shared Resource(const XeFgResourceV1& source)
{
    Shared result;
    result.texture12 = source.texture;
    result.width = source.width;
    result.height = source.height;
    return result;
}
fg::Backend& Backend() { return fg::XeFgBackend(); }
}

void BridgeLog(int kind, const char* format, ...)
{
    if (!logCallback) return;
    char message[1024];
    va_list args;
    va_start(args, format);
    std::vsnprintf(message, sizeof message, format, args);
    va_end(args);
    logCallback(kind, message);
}
namespace fg {
std::atomic<long long> g_presents{0}, g_frames{0}, g_generated{0}, g_markerRefusals{0};
std::atomic<int> g_lastPresented{0};
std::atomic<bool> g_hudWanted{true};
}
namespace {
const XeFgApiV1 api = {
    sizeof(XeFgApiV1), 1,
    [](const wchar_t* folder, IDXGIAdapter* adapter, char* error, uint32_t capacity) {
        return Guard(error, capacity, [&] { std::string why; if (!Backend().Start(folder, adapter, why)) throw std::runtime_error(why); });
    },
    [](ID3D12Device* device) { Backend().Bind(device); },
    [](ID3D12Device* device, ID3D12Device** queueDevice, IDXGIFactory2** factory, char* error, uint32_t capacity) {
        return Guard(error, capacity, [&] { Backend().Upgrade(device, queueDevice, factory); });
    },
    [](ID3D12CommandQueue* queue, HWND window, const DXGI_SWAP_CHAIN_DESC1* desc, const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fullscreen,
       IDXGIFactory2* factory, IDXGISwapChain1** chain, char* error, uint32_t capacity) {
        return Guard(error, capacity, [&] { if (!Backend().CreateDisplay(queue, window, desc, fullscreen, factory, chain)) throw std::runtime_error("XeFG display unavailable"); });
    },
    [] { Backend().ReleaseDisplay(); },
    [] { Backend().DisplayReleased(); },
    [] { return Backend().On() ? 1 : 0; },
    [](int multiplier, int target) { fg::SetXeFgOptions(multiplier, target); },
    [](int marker, int frame) { Backend().Marker(marker, frame); },
    [](int frame) { Backend().RenderSubmitStart(frame); },
    [](int start) { Backend().PresentMarker(start != 0); },
    [](int frame) { DXGI_SWAP_CHAIN_DESC1 desc{}; Backend().LeaveOut(frame, desc, nullptr); },
    [](int release) { Backend().Off(release != 0); },
    [](const XeFgInputsV1* input, char* error, uint32_t capacity) {
        return Guard(error, capacity, [&] {
            if (!input || input->size != sizeof(XeFgInputsV1)) throw std::runtime_error("XeFG frame ABI mismatch");
            fg::SlotInputs slot;
            slot.params = input->params;
            slot.depth = Resource(input->depth);
            slot.motion = Resource(input->motion);
            slot.hudless = Resource(input->hudless);
            fg::g_hudWanted = input->hudWanted != 0;
            DXGI_SWAP_CHAIN_DESC1 desc{};
            Backend().Use(slot, 0, desc, 0, nullptr);
        });
    },
    [] {
        Backend().After();
        return XeFgCountersV1{fg::g_lastPresented.load(), fg::g_frames.exchange(0), fg::g_generated.exchange(0)};
    },
    [](int enabled) { fg::SetXeFgCap(enabled != 0); },
    [](int fps) { fg::SetXeFgLimit(fps); },
    [] { XeFgMetricsV1 value{}; fg::ReadXeFgMetrics(&value.baseFpsMilli, &value.outputFpsMilli, &value.simToPresentUs); value.simToGpuUs = fg::ReadXeFgRenderLatency(); return value; },
    [] { XeFgDelayV1 value{}; fg::ReadXeFgDelay(&value.fgUs, &value.pcUs, &value.fgSamples, &value.pcSamples); return value; },
    [](int mode) { fg::SetXeFgLatencyMode(mode); },
    [] { return fg::ReadXeFgLatencyMode(); },
    [](int frame, int64_t qpc) { fg::SetXeFgInputStamp(frame, qpc); },
    [] { return fg::ReadXeFgInputUs(); }
};
}
extern "C" __declspec(dllexport) const XeFgApiV1* ForgeXeFG_GetApi(uint32_t version, XeFgLogV1 log)
{
    if (version != 1) return nullptr;
    logCallback = log;
    return &api;
}
