#include "local_model.h"
#include <windows.h>
#include <windowsx.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgi1_4.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <climits>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
constexpr float pi = 3.14159265358979323846f;
constexpr int sidebar = 252, header = 70, consoleHeight = 160;
constexpr RECT generateButton{20,107,232,149}, buildButton{20,185,122,224},
               breakButton{130,185,232,224}, coinButton{20,232,232,271},
               pauseButton{20,408,103,447}, memoryButton{111,408,232,447},
               viewButton{20,532,232,571}, slimeStatus{16,362,sidebar-2,405};
constexpr UINT frames = 2;

template<class T> struct Com {
    T* value = nullptr;
    ~Com() { if (value) value->Release(); }
    Com() = default;
    Com(const Com&) = delete;
    Com& operator=(const Com&) = delete;
    T* operator->() const { return value; }
    T** put() { if (value) value->Release(); value = nullptr; return &value; }
    T* get() const { return value; }
};
void check(HRESULT hr, const char* what) { if (FAILED(hr)) throw std::runtime_error(what); }
struct Vec { float x, y, z; };
Vec operator+(Vec a, Vec b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
Vec operator-(Vec a, Vec b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
Vec operator*(Vec a, float s) { return {a.x*s,a.y*s,a.z*s}; }
float dot(Vec a, Vec b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
Vec cross(Vec a, Vec b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
Vec unit(Vec a) { float n = std::sqrt(dot(a,a)); return n > 0 ? a*(1/n) : Vec{}; }
struct Color { float r,g,b; };
Color shade(Color c, float s) { return {c.r*s,c.g*s,c.b*s}; }
struct Vertex { float x,y,z,w,r,g,b; };

struct Camera {
    float yaw = -0.72f, pitch = 0.86f, distance = 31.f;
    Vec target{10.5f,0,10.5f}, eye{}, forward{}, right{}, up{};
    float aspect = 1;
    void update(int width, int height) {
        aspect = float(std::max(1,width))/float(std::max(1,height));
        eye = target + Vec{std::sin(yaw)*std::cos(pitch),std::sin(pitch),std::cos(yaw)*std::cos(pitch)}*distance;
        forward = unit(target-eye); right = unit(cross({0,1,0},forward)); up = cross(forward,right);
    }
    Vertex project(Vec p, Color c) const {
        Vec d = p-eye; float depth = dot(d,forward), f = 1.f/std::tan(pi/6.f);
        constexpr float nearPlane = .1f, farPlane = 200.f;
        return {dot(d,right)*f/aspect,dot(d,up)*f,depth*farPlane/(farPlane-nearPlane)-nearPlane*farPlane/(farPlane-nearPlane),depth,c.r,c.g,c.b};
    }
    bool ground(int px, int py, int width, int height, Vec& hit) const {
        if (width <= 0 || height <= 0) return false;
        float nx = 2.f*px/width-1.f, ny = 1.f-2.f*py/height;
        float f = 1.f/std::tan(pi/6.f);
        Vec direction = unit(forward + right*(nx*aspect/f) + up*(ny/f));
        if (direction.y >= -0.0001f) return false;
        float t = -eye.y/direction.y;
        if (t <= 0) return false;
        hit = eye + direction*t; return true;
    }
};

struct Geometry {
    std::vector<Vertex> vertices;
    const Camera& camera;
    explicit Geometry(const Camera& c): camera(c) { vertices.reserve(50000); }
    void tri(Vec a, Vec b, Vec c, Color color) {
        vertices.push_back(camera.project(a,color)); vertices.push_back(camera.project(b,color)); vertices.push_back(camera.project(c,color));
    }
    void quad(Vec a, Vec b, Vec c, Vec d, Color color) { tri(a,b,c,color); tri(a,c,d,color); }
    void box(float x, float y, float z, float sx, float sy, float sz, Color color) {
        Vec a{x,y,z}, b{x+sx,y,z}, c{x+sx,y,z+sz}, d{x,y,z+sz};
        Vec e=a+Vec{0,sy,0}, f=b+Vec{0,sy,0}, g=c+Vec{0,sy,0}, h=d+Vec{0,sy,0};
        quad(e,f,g,h,color); quad(a,b,f,e,shade(color,.72f)); quad(b,c,g,f,shade(color,.83f));
        quad(c,d,h,g,shade(color,.65f)); quad(d,a,e,h,shade(color,.78f));
    }
    void coin(float x, float z, float phase) {
        Color gold{1.f,.69f,.18f}, edge{.72f,.42f,.08f};
        constexpr int segments = 16;
        float angle = phase, cs = std::cos(angle), sn = std::sin(angle);
        Vec center{x,.48f,z}, axis{cs,0,sn}, normal{-sn,0,cs};
        for (int i=0;i<segments;++i) {
            float a=2*pi*i/segments,b=2*pi*(i+1)/segments;
            Vec p=axis*(.23f*std::cos(a))+Vec{0,.23f*std::sin(a),0};
            Vec q=axis*(.23f*std::cos(b))+Vec{0,.23f*std::sin(b),0};
            tri(center+normal*.045f,center+p+normal*.045f,center+q+normal*.045f,gold);
            tri(center-normal*.045f,center+q-normal*.045f,center+p-normal*.045f,gold);
            quad(center+p-normal*.045f,center+q-normal*.045f,center+q+normal*.045f,center+p+normal*.045f,edge);
        }
    }
    void blob(float x, float z, float time) {
        Color slime{.26f,.78f,.72f};
        constexpr int slices=20, rings=8;
        float bob=.025f*std::sin(time*2.f);
        for (int j=0;j<rings;++j) {
            float t0=(pi/2)*j/rings, t1=(pi/2)*(j+1)/rings;
            for (int i=0;i<slices;++i) {
                float a=2*pi*i/slices,b=2*pi*(i+1)/slices;
                auto point=[&](float t,float angle) { return Vec{x+.39f*std::cos(t)*std::cos(angle),.05f+bob+.48f*std::sin(t),z+.39f*std::cos(t)*std::sin(angle)}; };
                quad(point(t0,a),point(t0,b),point(t1,b),point(t1,a),shade(slime,.82f+.18f*std::sin(t1)));
            }
        }
        // Two little eyes face the initial camera.
        box(x-.19f,.23f+bob,z-.34f,.075f,.09f,.035f,{.08f,.20f,.22f});
        box(x+.10f,.23f+bob,z-.34f,.075f,.09f,.035f,{.08f,.20f,.22f});
    }
};

struct Renderer {
    HWND window = nullptr;
    int width = 0, height = 0;
    Com<ID3D12Device> device;
    Com<ID3D12CommandQueue> queue;
    Com<IDXGISwapChain3> swap;
    Com<ID3D12DescriptorHeap> rtvHeap, dsvHeap;
    Com<ID3D12Resource> back[frames], depth, upload;
    Com<ID3D12CommandAllocator> allocator;
    Com<ID3D12GraphicsCommandList> list;
    Com<ID3D12RootSignature> root;
    Com<ID3D12PipelineState> pipeline;
    Com<ID3D12Fence> fence;
    HANDLE eventHandle = nullptr;
    UINT rtvStep = 0;
    UINT64 fenceValue = 0;
    std::size_t uploadCapacity = 0;
    ~Renderer() { if (queue.get() && fence.get() && eventHandle) { try { wait(); } catch (...) {} } if (eventHandle) CloseHandle(eventHandle); }
    void wait() {
        UINT64 target = ++fenceValue;
        check(queue->Signal(fence.get(),target),"Could not signal the GPU.");
        if (fence->GetCompletedValue() < target) {
            check(fence->SetEventOnCompletion(target,eventHandle),"Could not wait for the GPU.");
            WaitForSingleObject(eventHandle,INFINITE);
        }
    }
    void targets() {
        D3D12_CPU_DESCRIPTOR_HANDLE handle=rtvHeap->GetCPUDescriptorHandleForHeapStart();
        for (UINT i=0;i<frames;++i) { check(swap->GetBuffer(i,IID_PPV_ARGS(back[i].put())),"Could not get the back buffer."); device->CreateRenderTargetView(back[i].get(),nullptr,handle); handle.ptr += rtvStep; }
        D3D12_HEAP_PROPERTIES heap{}; heap.Type=D3D12_HEAP_TYPE_DEFAULT; heap.CreationNodeMask=heap.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC desc{}; desc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D; desc.Width=width; desc.Height=height; desc.DepthOrArraySize=1; desc.MipLevels=1; desc.Format=DXGI_FORMAT_D32_FLOAT; desc.SampleDesc.Count=1; desc.Flags=D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
        D3D12_CLEAR_VALUE clear{}; clear.Format=DXGI_FORMAT_D32_FLOAT; clear.DepthStencil.Depth=1;
        check(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_DEPTH_WRITE,&clear,IID_PPV_ARGS(depth.put())),"Could not create the depth buffer.");
        device->CreateDepthStencilView(depth.get(),nullptr,dsvHeap->GetCPUDescriptorHandleForHeapStart());
    }
    void init(HWND hwnd, int w, int h) {
        window=hwnd; width=std::max(1,w); height=std::max(1,h);
        Com<IDXGIFactory4> factory; check(CreateDXGIFactory1(IID_PPV_ARGS(factory.put())),"Could not create DXGI factory.");
        check(D3D12CreateDevice(nullptr,D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(device.put())),"Direct3D 12 is unavailable. A DirectX 12 capable graphics driver is required.");
        D3D12_COMMAND_QUEUE_DESC q{}; q.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;
        check(device->CreateCommandQueue(&q,IID_PPV_ARGS(queue.put())),"Could not create command queue.");
        DXGI_SWAP_CHAIN_DESC1 sc{}; sc.Width=width; sc.Height=height; sc.Format=DXGI_FORMAT_R8G8B8A8_UNORM; sc.SampleDesc.Count=1; sc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT; sc.BufferCount=frames; sc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;
        Com<IDXGISwapChain1> initial; check(factory->CreateSwapChainForHwnd(queue.get(),hwnd,&sc,nullptr,nullptr,initial.put()),"Could not create swap chain.");
        check(initial->QueryInterface(IID_PPV_ARGS(swap.put())),"Could not access swap chain.");
        factory->MakeWindowAssociation(hwnd,DXGI_MWA_NO_ALT_ENTER);
        D3D12_DESCRIPTOR_HEAP_DESC hd{}; hd.NumDescriptors=frames; hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        check(device->CreateDescriptorHeap(&hd,IID_PPV_ARGS(rtvHeap.put())),"Could not create render target heap.");
        hd.NumDescriptors=1; hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
        check(device->CreateDescriptorHeap(&hd,IID_PPV_ARGS(dsvHeap.put())),"Could not create depth heap.");
        rtvStep=device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        targets();
        check(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(allocator.put())),"Could not create command allocator.");
        check(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.get(),nullptr,IID_PPV_ARGS(list.put())),"Could not create command list.");
        check(list->Close(),"Could not close command list.");
        D3D12_ROOT_SIGNATURE_DESC rs{}; rs.Flags=D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
        Com<ID3DBlob> signature, errors; check(D3D12SerializeRootSignature(&rs,D3D_ROOT_SIGNATURE_VERSION_1,signature.put(),errors.put()),"Could not serialize root signature.");
        check(device->CreateRootSignature(0,signature->GetBufferPointer(),signature->GetBufferSize(),IID_PPV_ARGS(root.put())),"Could not create root signature.");
        const char* shader = "struct V { float4 position : POSITION; float3 color : COLOR; }; struct P { float4 position : SV_POSITION; float3 color : COLOR; }; P vs(V v) { P p; p.position=v.position; p.color=v.color; return p; } float4 ps(P p) : SV_TARGET { return float4(p.color,1); }";
        Com<ID3DBlob> vs, ps;
        check(D3DCompile(shader,strlen(shader),nullptr,nullptr,nullptr,"vs","vs_5_0",0,0,vs.put(),errors.put()),"Could not compile vertex shader.");
        check(D3DCompile(shader,strlen(shader),nullptr,nullptr,nullptr,"ps","ps_5_0",0,0,ps.put(),errors.put()),"Could not compile pixel shader.");
        D3D12_INPUT_ELEMENT_DESC elements[]={{"POSITION",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,0,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},{"COLOR",0,DXGI_FORMAT_R32G32B32_FLOAT,0,16,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0}};
        D3D12_GRAPHICS_PIPELINE_STATE_DESC p{}; p.pRootSignature=root.get(); p.VS={vs->GetBufferPointer(),vs->GetBufferSize()}; p.PS={ps->GetBufferPointer(),ps->GetBufferSize()}; p.InputLayout={elements,2}; p.SampleMask=UINT_MAX;
        p.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID; p.RasterizerState.CullMode=D3D12_CULL_MODE_NONE; p.RasterizerState.DepthClipEnable=TRUE;
        auto& blend=p.BlendState.RenderTarget[0]; blend.SrcBlend=D3D12_BLEND_ONE; blend.DestBlend=D3D12_BLEND_ZERO; blend.BlendOp=D3D12_BLEND_OP_ADD; blend.SrcBlendAlpha=D3D12_BLEND_ONE; blend.DestBlendAlpha=D3D12_BLEND_ZERO; blend.BlendOpAlpha=D3D12_BLEND_OP_ADD; blend.LogicOp=D3D12_LOGIC_OP_NOOP; blend.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        p.DepthStencilState.DepthEnable=TRUE; p.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL; p.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_LESS; p.DepthStencilState.StencilEnable=FALSE;
        p.DepthStencilState.StencilReadMask=D3D12_DEFAULT_STENCIL_READ_MASK; p.DepthStencilState.StencilWriteMask=D3D12_DEFAULT_STENCIL_WRITE_MASK;
        p.DepthStencilState.FrontFace={D3D12_STENCIL_OP_KEEP,D3D12_STENCIL_OP_KEEP,D3D12_STENCIL_OP_KEEP,D3D12_COMPARISON_FUNC_ALWAYS}; p.DepthStencilState.BackFace=p.DepthStencilState.FrontFace;
        p.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; p.NumRenderTargets=1; p.RTVFormats[0]=DXGI_FORMAT_R8G8B8A8_UNORM; p.DSVFormat=DXGI_FORMAT_D32_FLOAT; p.SampleDesc.Count=1;
        check(device->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(pipeline.put())),"Could not create graphics pipeline.");
        check(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(fence.put())),"Could not create GPU fence.");
        eventHandle=CreateEvent(nullptr,FALSE,FALSE,nullptr); if (!eventHandle) throw std::runtime_error("Could not create GPU event.");
    }
    void resize(int w, int h) {
        if (!swap.get() || w <= 0 || h <= 0 || (w==width && h==height)) return;
        wait(); for (auto& buffer:back) { if (buffer.value) buffer.value->Release(); buffer.value=nullptr; }
        if (depth.value) depth.value->Release();
        depth.value=nullptr;
        width=w; height=h; check(swap->ResizeBuffers(frames,width,height,DXGI_FORMAT_R8G8B8A8_UNORM,0),"Could not resize swap chain."); targets();
    }
    void render(const std::vector<Vertex>& vertices) {
        if (!swap.get() || vertices.empty()) return;
        const std::size_t bytes=vertices.size()*sizeof(Vertex);
        if (bytes>uploadCapacity) {
            uploadCapacity=std::max(bytes,uploadCapacity*2);
            D3D12_HEAP_PROPERTIES heap{}; heap.Type=D3D12_HEAP_TYPE_UPLOAD; heap.CreationNodeMask=heap.VisibleNodeMask=1;
            D3D12_RESOURCE_DESC desc{}; desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER; desc.Width=uploadCapacity; desc.Height=1; desc.DepthOrArraySize=1; desc.MipLevels=1; desc.SampleDesc.Count=1; desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            check(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(upload.put())),"Could not create vertex buffer.");
        }
        void* mapped=nullptr; D3D12_RANGE range{0,0}; check(upload->Map(0,&range,&mapped),"Could not map vertex buffer."); memcpy(mapped,vertices.data(),bytes); upload->Unmap(0,nullptr);
        check(allocator->Reset(),"Could not reset command allocator."); check(list->Reset(allocator.get(),pipeline.get()),"Could not reset command list.");
        UINT index=swap->GetCurrentBackBufferIndex();
        D3D12_RESOURCE_BARRIER barrier{}; barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; barrier.Transition.pResource=back[index].get(); barrier.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES; barrier.Transition.StateBefore=D3D12_RESOURCE_STATE_PRESENT; barrier.Transition.StateAfter=D3D12_RESOURCE_STATE_RENDER_TARGET; list->ResourceBarrier(1,&barrier);
        auto rtv=rtvHeap->GetCPUDescriptorHandleForHeapStart(); rtv.ptr+=index*rtvStep; auto dsv=dsvHeap->GetCPUDescriptorHandleForHeapStart();
        const float clear[]={.91f,.93f,.91f,1}; list->ClearRenderTargetView(rtv,clear,0,nullptr); list->ClearDepthStencilView(dsv,D3D12_CLEAR_FLAG_DEPTH,1,0,0,nullptr); list->OMSetRenderTargets(1,&rtv,FALSE,&dsv);
        D3D12_VIEWPORT vp{0,0,float(width),float(height),0,1}; D3D12_RECT rect{0,0,width,height}; list->RSSetViewports(1,&vp); list->RSSetScissorRects(1,&rect);
        list->SetGraphicsRootSignature(root.get()); list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        D3D12_VERTEX_BUFFER_VIEW view{upload->GetGPUVirtualAddress(),UINT(bytes),sizeof(Vertex)}; list->IASetVertexBuffers(0,1,&view); list->DrawInstanced(UINT(vertices.size()),1,0,0);
        std::swap(barrier.Transition.StateBefore,barrier.Transition.StateAfter); list->ResourceBarrier(1,&barrier); check(list->Close(),"Could not close draw commands.");
        ID3D12CommandList* lists[]={list.get()}; queue->ExecuteCommandLists(1,lists); check(swap->Present(1,0),"Could not present frame."); wait();
    }
};

enum class Tool { build, erase, coin };
struct App {
    HWND mainWindow=nullptr, viewport=nullptr, console=nullptr;
    Renderer renderer;
    Maze maze{std::random_device{}()};
    Camera camera;
    Preferences preferences{};
    Slime slime;
    Tile lastTile{1,1};
    static constexpr float moveTime=.12f;
    float nextStep=.7f, travel=moveTime;
    bool paused=false, escaped=false;
    int collected=0, escapes=0;
    Goal lastGoal=Goal::wait;
    bool reportedGoal=false;
    std::wstring transcript;
    Tool tool=Tool::build;
    bool dragging=false, initialized=false;
    POINT last{};
    std::chrono::steady_clock::time_point started=std::chrono::steady_clock::now(), previous=started;
    void layout() {
        RECT r{}; GetClientRect(mainWindow,&r);
        MoveWindow(viewport,sidebar,header,std::max(1,int(r.right)-sidebar),std::max(1,int(r.bottom)-header-consoleHeight),TRUE);
        MoveWindow(console,sidebar+14,r.bottom-consoleHeight+32,std::max(1,int(r.right)-sidebar-28),consoleHeight-44,TRUE);
        if (initialized) { RECT v{}; GetClientRect(viewport,&v); renderer.resize(v.right,v.bottom); }
        InvalidateRect(mainWindow,nullptr,FALSE);
    }
    void resetCamera() { camera=Camera{}; }
    void log(const std::wstring& line) {
        if (transcript.size() > 16000) transcript.erase(0, transcript.find(L'\n', 8000) + 1);
        transcript += line + L"\r\n";
        SetWindowTextW(console,transcript.c_str());
        SendMessageW(console,EM_SETSEL,transcript.size(),transcript.size());
        SendMessageW(console,EM_SCROLLCARET,0,0);
    }
    void restartSlime() {
        lastTile=slime.position(); travel=moveTime; nextStep=.55f; escaped=false; reportedGoal=false;
    }
    void generate() {
        maze.generate(std::random_device{}()); slime.newMaze(); restartSlime(); collected=0;
        log(L"New maze. I will explore from the start and keep what I learned about choosing paths.");
        InvalidateRect(mainWindow,nullptr,FALSE);
    }
    void resetMemory() {
        slime.resetMemory(); restartSlime();
        log(L"Memory cleared. I am back at the start and have to map this maze again.");
        InvalidateRect(mainWindow,nullptr,FALSE);
    }
    void advanceSlime(float dt) {
        if (paused) return;
        travel=std::min(moveTime,travel+dt);
        nextStep-=dt;
        if (nextStep>0) return;
        if (escaped) { generate(); return; }
        nextStep=moveTime;
        lastTile=slime.position();
        const Step step=slime.step(maze,preferences);
        if (step.direction >= 0) { travel=0; InvalidateRect(mainWindow,&slimeStatus,FALSE); }
        if (step.collected) {
            ++collected;
            log(L"Picked up a coin. " + std::to_wstring(maze.coinCount()) + L" left in this maze.");
        }
        if (!reportedGoal || step.goal!=lastGoal || step.usedModel) {
            std::wstring message;
            switch (step.goal) {
            case Goal::coin: message=L"Heading toward a coin I spotted"; break;
            case Goal::explore: message=L"Exploring a passage I have not seen"; break;
            case Goal::exit: message=L"Heading for the exit"; break;
            case Goal::wait: message=L"I cannot reach a new passage or the exit. Break a wall to help me."; nextStep=.3f; break;
            case Goal::escaped:
                escaped=true; ++escapes; nextStep=1.3f;
                message=L"I reached the exit! Starting a fresh maze.";
                InvalidateRect(mainWindow,&slimeStatus,FALSE);
                break;
            }
            if (step.direction >= 0) {
                message+=L": "; message+=directions[step.direction];
                if (step.usedModel) message+=L" (TinyStories and memory ranked the tied routes)";
                message+=L".";
            }
            log(message); lastGoal=step.goal; reportedGoal=true;
        }
    }
    void click(int x,int y) {
        camera.update(renderer.width,renderer.height);
        Vec ground{};
        if (!camera.ground(x,y,renderer.width,renderer.height,ground)) return;
        int gx=int(std::floor(ground.x)), gz=int(std::floor(ground.z));
        bool hitWall=false;
        {
            // A visible wall blocks editing the ground behind it.
            float nx=2.f*x/renderer.width-1.f, ny=1.f-2.f*y/renderer.height;
            float f=1.f/std::tan(pi/6.f);
            Vec dir=unit(camera.forward+camera.right*(nx*camera.aspect/f)+camera.up*(ny/f));
            float closest=std::sqrt(dot(ground-camera.eye,ground-camera.eye));
            for (int z=0;z<Maze::size;++z) for (int xx=0;xx<Maze::size;++xx) if (maze.at(xx,z).wall) {
                float low=0, high=1e9f;
                const float origin[]={camera.eye.x,camera.eye.y,camera.eye.z};
                const float direction[]={dir.x,dir.y,dir.z};
                const float minimum[]={float(xx)+.035f,.025f,float(z)+.035f};
                const float maximum[]={float(xx)+.965f,1.05f,float(z)+.965f};
                for (int axis=0;axis<3;++axis) {
                    if (std::abs(direction[axis])<1e-6f) { if (origin[axis]<minimum[axis] || origin[axis]>maximum[axis]) high=-1; }
                    else { float a=(minimum[axis]-origin[axis])/direction[axis],b=(maximum[axis]-origin[axis])/direction[axis]; if (a>b) std::swap(a,b); low=std::max(low,a); high=std::min(high,b); }
                }
                if (low<=high && low<closest) { closest=low; gx=xx; gz=z; hitWall=true; }
            }
        }
        Tile tile{gx,gz};
        if (tool!=Tool::erase && (hitWall || tile==slime.position() || (tool==Tool::build && travel<moveTime && tile==lastTile))) return;
        const bool changed = tool==Tool::coin ? maze.addCoin(gx,gz) : maze.setWall(gx,gz,tool==Tool::build);
        if (changed) {
            slime.noticeEdit(maze,tile);
            log(tool==Tool::coin ? L"You placed a coin." : tool==Tool::build ? L"You built a wall." : L"You broke a wall.");
            reportedGoal=false;
            InvalidateRect(mainWindow,nullptr,FALSE);
        }
    }
    void tick() {
        auto now=std::chrono::steady_clock::now();
        float dt=std::min(.05f,std::chrono::duration<float>(now-previous).count()); previous=now;
        float time=std::chrono::duration<float>(now-started).count();
        if (GetForegroundWindow()==mainWindow && !IsIconic(mainWindow)) {
            Vec right{std::cos(camera.yaw),0,-std::sin(camera.yaw)};
            Vec forward{-std::sin(camera.yaw),0,-std::cos(camera.yaw)};
            if (GetAsyncKeyState('W')&0x8000) camera.target=camera.target+forward*(dt*9);
            if (GetAsyncKeyState('S')&0x8000) camera.target=camera.target-forward*(dt*9);
            if (GetAsyncKeyState('D')&0x8000) camera.target=camera.target+right*(dt*9);
            if (GetAsyncKeyState('A')&0x8000) camera.target=camera.target-right*(dt*9);
            camera.target.x=std::clamp(camera.target.x,-10.f,31.f); camera.target.z=std::clamp(camera.target.z,-10.f,31.f);
        }
        if (IsIconic(mainWindow)) { Sleep(20); return; }
        advanceSlime(dt);
        camera.update(renderer.width,renderer.height);
        Geometry geo(camera);
        geo.box(-.35f,-.18f,-.35f,Maze::size+.7f,.16f,Maze::size+.7f,{.35f,.43f,.39f});
        for (int z=0;z<Maze::size;++z) for (int x=0;x<Maze::size;++x) {
            const auto& cell=maze.at(x,z);
            Color tile = Maze::start(x,z) ? Color{.43f,.77f,.68f} : ((x+z)%2 ? Color{.79f,.83f,.76f} : Color{.83f,.86f,.79f});
            if (Maze::exit(x,z)) {
                tile={.30f,.55f,.89f};
                geo.box(x+.15f,.02f,z+.15f,.70f,.10f,.70f,{.37f,.67f,.98f});
                geo.box(x+.26f,.12f,z+.26f,.48f,.06f,.48f,{.71f,.89f,1.f});
                geo.box(x+.18f,.12f,z+.2f,.12f,.92f,.16f,{.45f,.75f,1.f});
                geo.box(x+.70f,.12f,z+.2f,.12f,.92f,.16f,{.45f,.75f,1.f});
                geo.box(x+.18f,.98f,z+.2f,.64f,.12f,.16f,{.45f,.75f,1.f});
            }
            geo.box(float(x)+.018f,-.015f,float(z)+.018f,.964f,.025f,.964f,tile);
            if (cell.wall) geo.box(float(x)+.035f,.025f,float(z)+.035f,.93f,1.025f,.93f,{.47f,.56f,.50f});
            if (cell.coin) geo.coin(x+.5f,z+.5f,time*1.3f);
        }
        Tile current=slime.position();
        const float blend=travel/moveTime;
        geo.blob(lastTile.x+.5f+(current.x-lastTile.x)*blend,lastTile.z+.5f+(current.z-lastTile.z)*blend,time);
        renderer.render(geo.vertices);
    }
};
App* app=nullptr;

void text(HDC dc, int x, int y, const wchar_t* value, COLORREF color, int size, int weight=FW_NORMAL) {
    HFONT font=CreateFontW(-size,0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    auto old=SelectObject(dc,font); SetBkMode(dc,TRANSPARENT); SetTextColor(dc,color); TextOutW(dc,x,y,value,int(wcslen(value))); SelectObject(dc,old); DeleteObject(font);
}
void fill(HDC dc, RECT r, COLORREF color) { HBRUSH brush=CreateSolidBrush(color); FillRect(dc,&r,brush); DeleteObject(brush); }
void button(HDC dc, RECT r, const wchar_t* label, bool active=false) {
    HBRUSH brush=CreateSolidBrush(active?RGB(38,79,66):RGB(255,255,252));
    HPEN pen=CreatePen(PS_SOLID,1,active?RGB(38,79,66):RGB(213,220,210));
    auto oldBrush=SelectObject(dc,brush); auto oldPen=SelectObject(dc,pen);
    RoundRect(dc,r.left,r.top,r.right,r.bottom,9,9);
    SelectObject(dc,oldBrush); SelectObject(dc,oldPen); DeleteObject(brush); DeleteObject(pen);
    text(dc,r.left+14,r.top+10,label,active?RGB(255,255,255):RGB(45,65,54),14,FW_SEMIBOLD);
}
bool within(int x,int y, RECT r) { return x>=r.left && x<r.right && y>=r.top && y<r.bottom; }
void paintUI(HWND hwnd) {
    PAINTSTRUCT ps{}; HDC dc=BeginPaint(hwnd,&ps); RECT client{}; GetClientRect(hwnd,&client);
    fill(dc,client,RGB(247,249,244));
    fill(dc,{0,0,client.right,header},RGB(255,255,252));
    fill(dc,{0,header-1,client.right,header},RGB(225,231,222));
    fill(dc,{sidebar-1,header,sidebar,client.bottom},RGB(225,231,222));
    fill(dc,{22,19,53,50},RGB(44,94,76));
    text(dc,30,21,L"M",RGB(255,255,255),20,FW_BOLD);
    text(dc,64,16,L"MAZE STUDIO",RGB(38,61,48),16,FW_BOLD);
    text(dc,64,38,L"A maze editor with an exploring slime",RGB(100,120,106),12);
    text(dc,20,84,L"YOUR MAZE",RGB(104,125,111),11,FW_BOLD);
    button(dc,generateButton,L"+   Generate new maze",true);
    text(dc,20,163,L"EDIT THE MAZE",RGB(104,125,111),11,FW_BOLD);
    button(dc,buildButton,L"+  Build",app->tool==Tool::build);
    button(dc,breakButton,L"-  Break",app->tool==Tool::erase);
    button(dc,coinButton,L"+  Place coin",app->tool==Tool::coin);
    text(dc,20,280,L"Select a tool, then click a tile.",RGB(90,110,96),12);
    text(dc,20,316,L"SLIME AI   /   OFFLINE",RGB(104,125,111),11,FW_BOLD);
    text(dc,20,339,L"TinyStories 260K   |   English",RGB(43,65,51),14,FW_SEMIBOLD);
    std::wstring status=std::to_wstring(app->collected)+L" collected  /  "+std::to_wstring(app->maze.coinCount())+L" left";
    text(dc,20,365,status.c_str(),RGB(70,101,82),13);
    status=std::to_wstring(app->escapes)+L" escapes  /  "+std::to_wstring(app->slime.stepsLearned())+L" steps learned";
    text(dc,20,385,status.c_str(),RGB(70,101,82),13);
    button(dc,pauseButton,app->paused?L"Resume":L"Pause",app->paused);
    button(dc,memoryButton,L"Reset memory");
    text(dc,20,465,L"CAMERA",RGB(104,125,111),11,FW_BOLD);
    text(dc,20,486,L"Right drag: Orbit   Wheel: Zoom",RGB(43,65,51),13);
    text(dc,20,507,L"W A S D: Move",RGB(43,65,51),13);
    button(dc,viewButton,L"Reset view");
    const int consoleTop=client.bottom-consoleHeight;
    fill(dc,{sidebar,consoleTop,client.right,consoleTop+1},RGB(219,228,219));
    text(dc,sidebar+14,consoleTop+9,L"SLIME CONSOLE",RGB(43,65,51),12,FW_BOLD);
    EndPaint(hwnd,&ps);
}
LRESULT CALLBACK viewportProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    switch (msg) {
    case WM_ERASEBKGND: return 1;
    case WM_RBUTTONDOWN: app->dragging=true; app->last={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)}; SetCapture(hwnd); return 0;
    case WM_RBUTTONUP: app->dragging=false; ReleaseCapture(); return 0;
    case WM_CAPTURECHANGED: app->dragging=false; return 0;
    case WM_MOUSEMOVE:
        if (app->dragging) { int x=GET_X_LPARAM(lp),y=GET_Y_LPARAM(lp); app->camera.yaw-=(x-app->last.x)*.008f; app->camera.pitch=std::clamp(app->camera.pitch+(y-app->last.y)*.008f,.25f,1.48f); app->last={x,y}; } return 0;
    case WM_MOUSEWHEEL: app->camera.distance=std::clamp(app->camera.distance*std::pow(.9f,float(GET_WHEEL_DELTA_WPARAM(wp))/WHEEL_DELTA),8.f,65.f); return 0;
    case WM_LBUTTONDOWN: SetFocus(hwnd); if (app->initialized) app->click(GET_X_LPARAM(lp),GET_Y_LPARAM(lp)); return 0;
    default: return DefWindowProcW(hwnd,msg,wp,lp);
    }
}
LRESULT CALLBACK mainProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    try {
        switch (msg) {
        case WM_CREATE:
            app->mainWindow=hwnd;
            app->viewport=CreateWindowExW(0,L"MazeViewport",L"",WS_CHILD|WS_VISIBLE,sidebar,header,1,1,hwnd,nullptr,GetModuleHandleW(nullptr),nullptr);
            app->console=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_VSCROLL|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL,0,0,1,1,hwnd,nullptr,GetModuleHandleW(nullptr),nullptr);
            if (!app->viewport || !app->console) return -1;
            SendMessageW(app->console,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
            return 0;
        case WM_SIZE: if (app->viewport) app->layout(); return 0;
        case WM_GETMINMAXINFO: { auto* info=reinterpret_cast<MINMAXINFO*>(lp); info->ptMinTrackSize={800,720}; return 0; }
        case WM_PAINT: paintUI(hwnd); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_LBUTTONDOWN: {
            int x=GET_X_LPARAM(lp),y=GET_Y_LPARAM(lp);
            if (within(x,y,generateButton)) app->generate();
            else if (within(x,y,buildButton)) app->tool=Tool::build;
            else if (within(x,y,breakButton)) app->tool=Tool::erase;
            else if (within(x,y,coinButton)) app->tool=Tool::coin;
            else if (within(x,y,pauseButton)) app->paused=!app->paused;
            else if (within(x,y,memoryButton)) app->resetMemory();
            else if (within(x,y,viewButton)) app->resetCamera();
            InvalidateRect(hwnd,nullptr,FALSE); return 0;
        }
        case WM_DESTROY: PostQuitMessage(0); return 0;
        default: return DefWindowProcW(hwnd,msg,wp,lp);
        }
    } catch (const std::exception& e) { MessageBoxA(hwnd,e.what(),"Maze Studio",MB_OK|MB_ICONERROR); PostQuitMessage(1); return 0; }
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE, PWSTR,int show) {
    try {
        App application; app=&application;
        std::wstring exePath(32768,L'\0');
        DWORD pathLength=GetModuleFileNameW(nullptr,exePath.data(),DWORD(exePath.size()));
        if (!pathLength || pathLength>=exePath.size()) throw std::runtime_error("Could not locate the application folder.");
        exePath.resize(pathLength);
        auto modelPath=std::filesystem::path(exePath).parent_path()/L"models"/L"stories260K.bin";
        application.preferences=loadLocalPreferences(modelPath);
        WNDCLASSEXW viewportClass{}; viewportClass.cbSize=sizeof(viewportClass); viewportClass.hInstance=instance; viewportClass.lpfnWndProc=viewportProc; viewportClass.lpszClassName=L"MazeViewport"; viewportClass.hCursor=LoadCursor(nullptr,IDC_CROSS);
        if (!RegisterClassExW(&viewportClass)) throw std::runtime_error("Could not register viewport window.");
        WNDCLASSEXW mainClass{}; mainClass.cbSize=sizeof(mainClass); mainClass.hInstance=instance; mainClass.lpfnWndProc=mainProc; mainClass.lpszClassName=L"MazeStudioWindow"; mainClass.hCursor=LoadCursor(nullptr,IDC_ARROW);
        if (!RegisterClassExW(&mainClass)) throw std::runtime_error("Could not register application window.");
        HWND hwnd=CreateWindowExW(0,mainClass.lpszClassName,L"Maze Studio",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,1200,800,nullptr,nullptr,instance,nullptr);
        if (!hwnd) throw std::runtime_error("Could not create application window.");
        application.layout(); RECT v{}; GetClientRect(application.viewport,&v); application.renderer.init(application.viewport,v.right,v.bottom); application.initialized=true;
        application.log(L"Loaded TinyStories 260K locally. My choices and console use English.");
        application.log(L"I will search for coins and find a way to the blue exit.");
        ShowWindow(hwnd,show); UpdateWindow(hwnd);
        MSG msg{};
        while (msg.message!=WM_QUIT) {
            if (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
            else application.tick();
        }
        app=nullptr; return int(msg.wParam);
    } catch (const std::exception& e) { MessageBoxA(nullptr,e.what(),"Maze Studio",MB_OK|MB_ICONERROR); return 1; }
}
