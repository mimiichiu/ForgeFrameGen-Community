#pragma once
#include "frame_generation_backend.h"
#include "../tools/framewarp-probe/latewarp.h"
#include "xefg_latency.h"
#include <array>
#include <atomic>
#include <string>

namespace fg {
// Separate display queue; the game never waits for a free capture slot.
class IndependentWarp {
public:
    using Target = bool (*)(const FrameParams&, FrameParams&, int64_t&, bool&);
    bool Capture(ID3D12Device*, IDXGIAdapter*, const std::wstring&, HWND, ID3D12GraphicsCommandList*, ID3D12Resource*, const SlotInputs&, int64_t, Latewarp&, Target);
    void Publish(ID3D12CommandQueue*);
    void Stop();
    bool Running() const { return thread != nullptr; }
    void SetHistory(bool enabled) { repairHistory = enabled; }
    bool Active() const { return shown.load(); }
    int OutputFpsMilli() const { return fps.load(); }
    int InputUs() const { return timing.ReadInputDelay(); }
    XeFgDelayMetrics Delay() const { return timing.Read(); }
    int GpuUs() const { return gpuUs.load(); }
    long long Evaluations() const { return evaluated.load(); }
    long long Corrections() const { return corrections.load(); }
private:
    struct CaptureSlot {
        std::atomic<int> state{0}; // free, recording, ready, reading
        Microsoft::WRL::ComPtr<ID3D12Resource> color, depth, hud, mask, final;
        FrameParams camera{};
        int64_t simulation=0;
        uint64_t value=0;
    };
    static DWORD WINAPI Entry(void*);
    void Run();
    bool Init(ID3D12Device*,IDXGIAdapter*,const std::wstring&,HWND,const SlotInputs&,ID3D12Resource*,Latewarp&,Target);
    std::array<CaptureSlot,3> captures{};
    Microsoft::WRL::ComPtr<ID3D12Device> device;
    Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
    Microsoft::WRL::ComPtr<ID3D12Fence> producer;
    HANDLE thread=nullptr;
    HWND window=nullptr;
    std::wstring folder;
    Latewarp* warp=nullptr;
    Target target=nullptr;
    int pending=-1;
    UINT width=0,height=0;
    uint64_t serial=0;
    std::atomic<bool> stopping{false}, failed{false}, shown{false}, repairHistory{false};
    std::atomic<int> fps{0},gpuUs{-1};
    std::atomic<long long> evaluated{0},corrections{0};
    XeFgLatency timing;
};
}
