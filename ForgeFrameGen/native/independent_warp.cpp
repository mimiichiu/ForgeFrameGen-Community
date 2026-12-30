#include "independent_warp.h"
#include "vendor/reflex2warp/overlay.h"
#include "warp_history.h"
#include <DirectXMath.h>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <cmath>
using Microsoft::WRL::ComPtr;
namespace r2w {
HMODULE self_module() { HMODULE m=nullptr; GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&self_module),&m);return m; }
void logf(Log level,const char* fmt,...){char b[512]{};va_list args;va_start(args,fmt);vsnprintf(b,sizeof b,fmt,args);va_end(args);BridgeLog(level==Log::error?LogFailure:LogInfo,"Independent Warp: %s",b);}
}
namespace fg {
namespace {
using Clock=std::chrono::steady_clock;
D3D12_RESOURCE_BARRIER Transition(ID3D12Resource* r,D3D12_RESOURCE_STATES a,D3D12_RESOURCE_STATES b){D3D12_RESOURCE_BARRIER x{};x.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;x.Transition={r,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,a,b};return x;}
bool Texture(ID3D12Device* d,const D3D12_RESOURCE_DESC& source,D3D12_RESOURCE_FLAGS flags,D3D12_RESOURCE_STATES state,ComPtr<ID3D12Resource>& result){auto desc=source;desc.Flags=flags;D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_DEFAULT;heap.CreationNodeMask=heap.VisibleNodeMask=1;return SUCCEEDED(d->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,state,nullptr,IID_PPV_ARGS(&result)));}
void Copy(ID3D12GraphicsCommandList* list,ID3D12Resource* source,ID3D12Resource* dest,D3D12_RESOURCE_STATES before){
    auto b=Transition(dest,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_DEST);list->ResourceBarrier(1,&b);
    auto a=Transition(source,before,D3D12_RESOURCE_STATE_COPY_SOURCE);if(before!=D3D12_RESOURCE_STATE_COPY_SOURCE)list->ResourceBarrier(1,&a);
    list->CopyResource(dest,source);std::swap(b.Transition.StateBefore,b.Transition.StateAfter);list->ResourceBarrier(1,&b);
    if(before!=D3D12_RESOURCE_STATE_COPY_SOURCE){std::swap(a.Transition.StateBefore,a.Transition.StateAfter);list->ResourceBarrier(1,&a);}
}
void View(const FrameParams& c,float* m){
    for(int i=0;i<3;++i){m[i*4]=c.cameraRight[i];m[i*4+1]=c.cameraUp[i];m[i*4+2]=-c.cameraForward[i];m[i*4+3]=0;}
    m[12]=m[13]=m[14]=0;m[15]=1;
    for(int i=0;i<3;++i){m[12]-=c.cameraPosition[i]*c.cameraRight[i];m[13]-=c.cameraPosition[i]*c.cameraUp[i];m[14]+=c.cameraPosition[i]*c.cameraForward[i];}
}
int Refresh(HWND window){MONITORINFOEXW monitor{};monitor.cbSize=sizeof monitor;DEVMODEW mode{};mode.dmSize=sizeof mode;if(GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&monitor)&&EnumDisplaySettingsW(monitor.szDevice,ENUM_CURRENT_SETTINGS,&mode)&&mode.dmDisplayFrequency>=30)return std::clamp(static_cast<int>(mode.dmDisplayFrequency),30,360);return 60;}
}
bool IndependentWarp::Init(ID3D12Device* d,IDXGIAdapter* a,const std::wstring& dir,HWND hwnd,const SlotInputs& in,ID3D12Resource* source,Latewarp& lw,Target fn){
    if(!hwnd || r2w::Overlay::rtss_loaded() || source->GetDesc().Format!=DXGI_FORMAT_R8G8B8A8_UNORM || !in.warpMask.texture12) return false;
    device=d;adapter=a;window=hwnd;folder=dir;warp=&lw;target=fn;width=in.warpDepth.width;height=in.warpDepth.height;
    if(FAILED(d->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&producer))))return false;
    for(auto& s:captures){
        if(!Texture(d,in.hudless.texture12->GetDesc(),D3D12_RESOURCE_FLAG_NONE,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,s.color)||!Texture(d,in.warpDepth.texture12->GetDesc(),D3D12_RESOURCE_FLAG_NONE,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,s.depth)||!Texture(d,in.hud.texture12->GetDesc(),D3D12_RESOURCE_FLAG_NONE,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,s.hud)||!Texture(d,in.warpMask.texture12->GetDesc(),D3D12_RESOURCE_FLAG_NONE,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,s.mask)||!Texture(d,source->GetDesc(),D3D12_RESOURCE_FLAG_NONE,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,s.final))return false;
    }
    stopping=false;failed=false;thread=CreateThread(nullptr,0,Entry,this,0,nullptr);return thread!=nullptr;
}
bool IndependentWarp::Capture(ID3D12Device* d,IDXGIAdapter* a,const std::wstring& dir,HWND hwnd,ID3D12GraphicsCommandList* list,ID3D12Resource* source,const SlotInputs& in,int64_t simulation,Latewarp& lw,Target fn){
    if(!thread && !Init(d,a,dir,hwnd,in,source,lw,fn)){Stop();return false;}
    if(failed || stopping || width!=in.warpDepth.width || height!=in.warpDepth.height || !in.warpMask.texture12 || r2w::Overlay::rtss_loaded()){Stop();return false;}
    if(pending>=0)return true;
    for(unsigned i=0;i<captures.size();++i){auto& s=captures[i];int expected=0;if(!s.state.compare_exchange_strong(expected,1))continue;
        Copy(list,in.hudless.texture12.Get(),s.color.Get(),D3D12_RESOURCE_STATE_COMMON);Copy(list,in.warpDepth.texture12.Get(),s.depth.Get(),D3D12_RESOURCE_STATE_COMMON);Copy(list,in.hud.texture12.Get(),s.hud.Get(),D3D12_RESOURCE_STATE_COMMON);Copy(list,in.warpMask.texture12.Get(),s.mask.Get(),D3D12_RESOURCE_STATE_COMMON);Copy(list,source,s.final.Get(),D3D12_RESOURCE_STATE_COPY_SOURCE);
        s.camera=in.params;s.simulation=simulation;pending=static_cast<int>(i);break;
    }
    return true;
}
void IndependentWarp::Publish(ID3D12CommandQueue* queue){if(pending<0)return;auto& s=captures[static_cast<unsigned>(pending)];s.value=++serial;if(FAILED(queue->Signal(producer.Get(),serial))){s.state=0;failed=true;}else s.state.store(2,std::memory_order_release);pending=-1;}
DWORD WINAPI IndependentWarp::Entry(void* ptr){auto& self=*static_cast<IndependentWarp*>(ptr);try{self.Run();}catch(...){self.failed=true;}self.shown=false;return 0;}
void IndependentWarp::Run(){
    ComPtr<ID3D12CommandQueue> queue;D3D12_COMMAND_QUEUE_DESC queueDesc{};queueDesc.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;
    ComPtr<ID3D12CommandAllocator> allocator;ComPtr<ID3D12GraphicsCommandList> list;ComPtr<ID3D12Fence> done;
    if(FAILED(device->CreateCommandQueue(&queueDesc,IID_PPV_ARGS(&queue)))||FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator)))||FAILED(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),nullptr,IID_PPV_ARGS(&list)))||FAILED(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&done)))){failed=true;return;}
    list->Close();HANDLE event=CreateEventW(nullptr,FALSE,FALSE,nullptr);if(!event){failed=true;return;}struct Close{HANDLE handle;~Close(){CloseHandle(handle);}} close{event};
    r2w::Overlay overlay; r2w::Overlay::Config config{};config.game=window;config.queue=queue.Get();config.width=width;config.height=height;config.format=DXGI_FORMAT_R8G8B8A8_UNORM;
    char why[256]{}; if(!overlay.ensure(config,why,sizeof why)||overlay.format()!=DXGI_FORMAT_R8G8B8A8_UNORM){BridgeLog(LogInfo,"Independent Warp unavailable: %s",why);failed=true;return;}
    ComPtr<ID3D12Resource> output;auto tex=overlay.current_back_buffer()->GetDesc();if(!Texture(device.Get(),tex,D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,output)){failed=true;return;}
    ComPtr<ID3D12Resource> matrix, queryReadback; ComPtr<ID3D12QueryHeap> queries; uint64_t frequency=0;
    D3D12_HEAP_PROPERTIES upload{};upload.Type=D3D12_HEAP_TYPE_UPLOAD;upload.CreationNodeMask=upload.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC buffer{};buffer.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;buffer.Width=256;buffer.Height=1;buffer.DepthOrArraySize=1;buffer.MipLevels=1;buffer.SampleDesc.Count=1;buffer.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if(FAILED(device->CreateCommittedResource(&upload,D3D12_HEAP_FLAG_NONE,&buffer,D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&matrix)))){failed=true;return;}
    upload.Type=D3D12_HEAP_TYPE_READBACK;buffer.Width=16;D3D12_QUERY_HEAP_DESC q{};q.Type=D3D12_QUERY_HEAP_TYPE_TIMESTAMP;q.Count=2;
    const bool timed=SUCCEEDED(queue->GetTimestampFrequency(&frequency))&&SUCCEEDED(device->CreateQueryHeap(&q,IID_PPV_ARGS(&queries)))&&SUCCEEDED(device->CreateCommittedResource(&upload,D3D12_HEAP_FLAG_NONE,&buffer,D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&queryReadback)));
    WarpHistory history;
    if(!warp->ready()){wchar_t temp[MAX_PATH]{};if(!GetTempPathW(MAX_PATH,temp)||!warp->init(device.Get(),adapter.Get(),folder,std::wstring(temp)+L"ForgeFrameGen.FrameWarp")){failed=true;return;}}
    timing.Start(overlay.swapchain());
    const auto interval=std::chrono::microseconds(1000000/Refresh(window));auto tick=Clock::now();auto sample=tick;int draws=0,current=-1;UINT64 completed=0;
    BridgeLog(LogInfo,"Independent Warp presenter initialized at %d Hz.",Refresh(window));
    while(!stopping && !failed){
        overlay.pump();if(r2w::Overlay::rtss_loaded()){failed=true;break;}
        const auto now=Clock::now();if(now<tick){Sleep(1);continue;}tick=std::max(tick+interval,now);
        int newest=-1;uint64_t latest=0;const auto ready=producer->GetCompletedValue();if(ready==UINT64_MAX){failed=true;break;}
        for(unsigned i=0;i<captures.size();++i){auto& s=captures[i];if(s.state.load(std::memory_order_acquire)==2 && s.value<=ready && s.value>latest){latest=s.value;newest=static_cast<int>(i);}}
        if(newest>=0){if(current>=0)captures[static_cast<unsigned>(current)].state=0;current=newest;captures[static_cast<unsigned>(current)].state=3;for(unsigned i=0;i<captures.size();++i)if(static_cast<int>(i)!=current&&captures[i].state.load()==2&&captures[i].value<=ready)captures[i].state=0;}
        if(current<0 || !overlay.track()){overlay.show(false);shown=false;continue;}
        auto& s=captures[static_cast<unsigned>(current)];FrameParams desired{};int64_t input=0;bool corrected=false;
        if(!target(s.camera,desired,input,corrected)){overlay.show(false);shown=false;continue;}
        if(FAILED(allocator->Reset())||FAILED(list->Reset(allocator.Get(),nullptr))){failed=true;break;}
        float rendered[16]{},targetView[16]{};View(s.camera,rendered);View(desired,targetView);
        float matrices[32]{};Latewarp::buildMatrixBuffer(matrices,targetView,desired.viewToClip,rendered,s.camera.viewToClip);void* mapped=nullptr;D3D12_RANGE none{0,0};if(FAILED(matrix->Map(0,&none,&mapped))){failed=true;break;}memcpy(mapped,matrices,sizeof matrices);matrix->Unmap(0,nullptr);
        if(timed)list->EndQuery(queries.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0);
        WarpInputs in{};in.hudless=s.color.Get();in.depth=s.depth.Get();in.uiColorAlpha=s.hud.Get();in.noWarpMask=s.mask.Get();in.backbuffer=s.final.Get();in.output=output.Get();in.width=width;in.height=height;in.depthInverted=s.camera.depthInverted!=0;in.premultipliedUIAlpha=true;in.renderedWorldToView=rendered;in.renderedViewToClip=s.camera.viewToClip;in.targetWorldToView=targetView;in.targetViewToClip=desired.viewToClip;in.matrixBuffer=matrix.Get();
        if(!warp->evaluate(list.Get(),in)){list->Close();failed=true;break;}
        if(repairHistory){SlotInputs captured;captured.params=s.camera;captured.hudless.texture12=s.color;captured.warpDepth.texture12=s.depth;captured.warpDepth.width=width;captured.warpDepth.height=height;captured.hud.texture12=s.hud;captured.warpMask.texture12=s.mask;captured.warpMatrix=matrix;history.Record(device.Get(),list.Get(),0,captured,output.Get(),rendered);}
        if(timed){list->EndQuery(queries.Get(),D3D12_QUERY_TYPE_TIMESTAMP,1);list->ResolveQueryData(queries.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0,2,queryReadback.Get(),0);}
        auto* back=overlay.current_back_buffer();if(!back){failed=true;break;}
        D3D12_RESOURCE_BARRIER transitions[]={Transition(output.Get(),D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COPY_SOURCE),Transition(back,D3D12_RESOURCE_STATE_PRESENT,D3D12_RESOURCE_STATE_COPY_DEST)};
        list->ResourceBarrier(2,transitions);list->CopyResource(back,output.Get());for(auto& b:transitions)std::swap(b.Transition.StateBefore,b.Transition.StateAfter);list->ResourceBarrier(2,transitions);
        if(FAILED(list->Close())){failed=true;break;}ID3D12CommandList* lists[]={list.Get()};queue->ExecuteCommandLists(1,lists);
        if(s.simulation>0)timing.SimulationAt(s.camera.frame,s.simulation);timing.PresentStart(s.camera.frame,input);
        const auto result=overlay.present();if(result!=S_OK){overlay.show(false);shown=false;if(FAILED(result))failed=true;}
        else{timing.PresentEnd(1,false);overlay.show(true);shown=true;++draws;++evaluated;if(corrected)++corrections;}
        if(FAILED(queue->Signal(done.Get(),++completed))){failed=true;break;}
        if(done->GetCompletedValue()<completed){if(FAILED(done->SetEventOnCompletion(completed,event))||WaitForSingleObject(event,2000)!=WAIT_OBJECT_0){failed=true;break;}}
        if(timed&&frequency){void* read=nullptr;D3D12_RANGE range{0,16};if(SUCCEEDED(queryReadback->Map(0,&range,&read))){auto* ticks=static_cast<uint64_t*>(read);if(ticks[1]>=ticks[0])gpuUs=static_cast<int>((ticks[1]-ticks[0])*1000000.0/frequency);D3D12_RANGE written{0,0};queryReadback->Unmap(0,&written);}}
        const auto duration=std::chrono::duration<double>(Clock::now()-sample).count();if(duration>=.5){fps=static_cast<int>(draws*1000.0/duration);sample=Clock::now();draws=0;}
    }
    overlay.show(false);shown=false;timing.Stop();fps=0;if(current>=0)captures[static_cast<unsigned>(current)].state=0;
}
void IndependentWarp::Stop(){
    stopping=true;if(thread){WaitForSingleObject(thread,INFINITE);CloseHandle(thread);thread=nullptr;}
    // The caller uses this only after the game queue has drained, or when
    // no new captures are submitted and all previously published copies finish.
    if(producer&&serial&&producer->GetCompletedValue()<serial){HANDLE event=CreateEventW(nullptr,FALSE,FALSE,nullptr);if(event){if(SUCCEEDED(producer->SetEventOnCompletion(serial,event)))WaitForSingleObject(event,2000);CloseHandle(event);}}
    for(auto& s:captures){s.color.Reset();s.depth.Reset();s.hud.Reset();s.mask.Reset();s.final.Reset();s.state=0;s.value=0;}
    producer.Reset();device.Reset();adapter.Reset();pending=-1;serial=0;failed=false;stopping=false;shown=false;fps=0;gpuUs=-1;
}
}
