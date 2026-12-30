// ForgeFrameGen's adapter: load the separate XeFG extension only when selected.
#include "xefg_extension_api.h"
#include "frame_generation_backend.h"
#include <algorithm>
#include <stdexcept>

namespace fg {
namespace {
std::atomic<int> multiplier{3}, targetFps{0}, outputLimit{0}, syncMode{0};
std::atomic<bool> capTarget{false};
std::atomic<int> latencyPreference{0}, activeLatencyMode{0}, renderLatencyUs{-1};
std::atomic<int> baseFpsMilli{0}, outputFpsMilli{0}, simToPresentUs{-1};
std::atomic<int> measuredInput{-1};
std::atomic<int> measuredFg{-1}, measuredPc{-1}, measuredFgSamples{0}, measuredPcSamples{0};
void LogExtension(int kind, const char* message) { BridgeLog(kind, "%s", message); }
void Require(int result, const char* error) { if (!result) throw std::runtime_error(*error ? error : "XeFG extension failed"); }
XeFgResourceV1 Resource(const Shared& input) { return {input.texture12.Get(), input.width, input.height}; }

class XeFgBridge final : public Backend {
    HMODULE module = nullptr;
    const XeFgApiV1* api = nullptr;
    int presentingFrame = 0;
public:
    bool Start(const wchar_t* folder, IDXGIAdapter* adapter, std::string& why) override
    {
        const auto path = std::wstring(folder) + L"\\ForgeFrameGen.XeFG.dll";
        module = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if (!module) { why = "ForgeFrameGen.XeFG.dll is missing"; return false; }
        auto getApi = reinterpret_cast<XeFgGetApiV1>(GetProcAddress(module, "ForgeXeFG_GetApi"));
        api = getApi ? getApi(1, LogExtension) : nullptr;
        if (!api || api->version != 1 || api->size < sizeof(XeFgApiV1)) { why = "XeFG extension ABI mismatch"; return false; }
        char error[256]{};
        if (!api->start(folder, adapter, error, sizeof error)) { why = error; return false; }
        return true;
    }
    void Bind(ID3D12Device* device) override { api->bind(device); }
    void Upgrade(ID3D12Device* device, ID3D12Device** queueDevice, IDXGIFactory2** factory) override
    {
        char error[256]{}; Require(api->upgrade(device, queueDevice, factory, error, sizeof error), error);
    }
    bool CreateDisplay(ID3D12CommandQueue* queue, HWND window, const DXGI_SWAP_CHAIN_DESC1* desc,
        const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fullscreen, IDXGIFactory2* factory, IDXGISwapChain1** chain) override
    {
        char error[256]{}; Require(api->createDisplay(queue, window, desc, fullscreen, factory, chain, error, sizeof error), error); return true;
    }
    void ReleaseDisplay() override { if (api) api->releaseDisplay(); }
    void DisplayReleased() override { if (api) api->displayReleased(); }
    int Kind() const override { return 3; }
    bool On() const override { return api && api->on() != 0; }
    void Admit(const SlotInputs& inputs, int frame, unsigned, Skip& why, const char*& off, char*, size_t) override
    {
        if (inputs.params.frame != frame) { why = SkipOtherFrame; off = "XeFG inputs belong to another frame"; }
        else if (!inputs.params.depthInverted) { why = SkipUnsupported; off = "XeFG requires reversed-Z depth"; }
    }
    void Marker(int marker, int frame) override { if (marker == 0) api->setLatencyMode(latencyPreference.load()); api->marker(marker, frame); activeLatencyMode = api->latencyMode(); }
    void RenderSubmitStart(int frame) override { presentingFrame = frame; api->renderStart(frame); }
    void PresentMarker(bool start) override { if (start) api->setInputStamp(presentingFrame, FrameInputStamp(presentingFrame)); api->presentMarker(start ? 1 : 0); }
    void LeaveOut(int frame, const DXGI_SWAP_CHAIN_DESC1&, ID3D12Resource*) override { api->leaveOut(frame); }
    void Off(bool release = false) override { if (api) api->off(release ? 1 : 0); }
    void Use(const SlotInputs& inputs, unsigned, const DXGI_SWAP_CHAIN_DESC1&, UINT, ID3D12Resource*) override
    {
        api->setOptions(multiplier, targetFps);
        api->setCap(capTarget ? 1 : 0);
        api->setLimit(outputLimit);
        const XeFgInputsV1 frame{sizeof(XeFgInputsV1), inputs.params, Resource(inputs.depth), Resource(inputs.motion), Resource(inputs.hudless), g_hudWanted ? 1u : 0u};
        char error[256]{}; Require(api->use(&frame, error, sizeof error), error);
    }
    void After() override
    {
        const auto result = api->after();
        const auto metrics = api->metrics();
        const auto timing = api->delay();
        measuredInput = api->inputDelay();
        measuredFg = timing.fgUs; measuredPc = timing.pcUs; measuredFgSamples = timing.fgSamples; measuredPcSamples = timing.pcSamples;
        baseFpsMilli = metrics.baseFpsMilli; outputFpsMilli = metrics.outputFpsMilli; simToPresentUs = metrics.simToPresentUs; renderLatencyUs = metrics.simToGpuUs;
        g_lastPresented = result.presented;
        g_frames += result.frames;
        g_generated += result.generated;
    }
};
}
Backend& XeFgBackend() { static XeFgBridge bridge; return bridge; }
void SetXeFgOptions(int maxMultiplier, int target) { multiplier = std::clamp(maxMultiplier, 2, 6); targetFps = std::clamp(target, 0, 300); }
void SetXeFgLatencyMode(int mode) { latencyPreference = std::clamp(mode, 0, 2); }
int ReadXeFgLatencyMode() { return activeLatencyMode.load(); }
int ReadXeFgRenderLatency() { return renderLatencyUs.load(); }
void SetXeFgCap(bool enabled) { capTarget = enabled; }
void SetXeFgLimit(int fps) { outputLimit = std::clamp(fps, 0, 300); }
void ReadXeFgMetrics(int* base, int* output, int* latency) { *base = baseFpsMilli; *output = outputFpsMilli; *latency = simToPresentUs; }
int ReadXeFgInputUs() { return measuredInput.load(); }
void ReadXeFgDelay(int* fgUs, int* pcUs, int* fgSamples, int* pcSamples)
{
    *fgUs = measuredFg; *pcUs = measuredPc; *fgSamples = measuredFgSamples; *pcSamples = measuredPcSamples;
}
void SetXeFgVSync(int mode) { syncMode = std::clamp(mode, 0, 2); }
void ApplyXeFgVSync(UINT& interval, UINT& flags, UINT chainFlags)
{
    const int mode = syncMode.load();
    if (mode == 0) return;
    interval = mode == 2 ? 1 : 0;
    if (interval || !(chainFlags & DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING)) flags &= ~DXGI_PRESENT_ALLOW_TEARING;
    else flags |= DXGI_PRESENT_ALLOW_TEARING;
}
}
