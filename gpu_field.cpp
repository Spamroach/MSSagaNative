#define NOMINMAX
#include "preferences.h"
#include "gpu_field.h"
#include <SDL3/SDL.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cmath>
#include <format>
#include <iostream>
#include <stdexcept>

namespace field {
using Microsoft::WRL::ComPtr;
namespace {
void hr(HRESULT result, const char* what) {
    if (FAILED(result)) throw std::runtime_error(std::format("{} failed ({:#x})",what,unsigned(result)));
}

constexpr char shader[] = R"(
cbuffer Scene : register(b0) {
    float4 eyeNear;
    float4 angles;
    float4 projection, depthParams, fog;
    float4 material[1024];
    float4 lightColor[3], lightDir[3];
};
cbuffer Pose : register(b1) { row_major float4x4 bones[1024]; };
struct Out {
    float4 position : SV_Position;
    float2 uv : TEXCOORD;
    float4 color : COLOR;
    float2 clipDistance : SV_ClipDistance0;
};
Out vs(float3 pos : POSITION, float2 uv : TEXCOORD, float4 color : COLOR, uint bone : BLENDINDICES, float4 normal : NORMAL) {
    Out o;
    bool suit = bone != 0;
    if (suit) pos = mul(float4(pos,1), bones[bone-1]).xyz;
    float3 p = pos-eyeNear.xyz;
    float right = p.x*angles.x + p.z*angles.y;
    float forward = p.x*angles.y - p.z*angles.x;
    float up = p.y*angles.z - forward*angles.w;
    float z = p.y*angles.w + forward*angles.z;
    // A common reversed depth mapping keeps suit and world depths comparable.
    o.position = float4(right*projection.x,up*projection.y,depthParams.x,z);
    o.clipDistance = float2(z - (suit ? depthParams.y : eyeNear.w),projection.z-z);
    o.uv = uv;
    o.color = color;
    if (bone > 1 && lightColor[0].w > 0 && dot(normal.xyz,normal.xyz)>0) {
        float3 n=mul(float4(normal.xyz,0),bones[bone-1]).xyz;
        n*=rsqrt(max(dot(n,n),1e-12));
        float3 lit=lightColor[0].rgb;
        [unroll] for(int j=1;j<=2;++j)
            lit+=lightColor[j].rgb*max(0,dot(n,lightDir[j].xyz));
        o.color.rgb=saturate(lit);
    }
    if (suit && projection.w != 0) {
        o.uv += material[bone-1].zx;
        o.color.a *= material[bone-1].y;
    }
    return o;
}
Texture2D surface : register(t0);
SamplerState nearestWrap : register(s0);
float3 distanceFog(float3 color,float inverseZ) {
    if (fog.w==0) return color;
    return lerp(color,fog.rgb,saturate((rcp(inverseZ)-depthParams.z)*fog.w));
}
float4 ps(Out i) : SV_Target {
    float4 texel = surface.Sample(nearestWrap, i.uv);
    clip(texel.a - 79.5/255.0);
    return float4(distanceFog(floor(saturate(texel.rgb*i.color.rgb)*255.0)/255.0,i.position.w),1);
}
float4 marker(Out i) : SV_Target {
    float4 c=surface.Sample(nearestWrap,i.uv)*i.color;
    clip(c.a-0.001);
    c.rgb=distanceFog(c.rgb,i.position.w);
    return c;
}
)";
ComPtr<ID3DBlob> compile(const char* entry, const char* profile) {
    ComPtr<ID3DBlob> result, error;
    HRESULT status = D3DCompile(shader, sizeof(shader)-1, "field", nullptr, nullptr, entry, profile,
                                D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &result, &error);
    if (FAILED(status) && error) throw std::runtime_error(static_cast<const char*>(error->GetBufferPointer()));
    hr(status,"Compile field shader");
    return result;
}
struct MeshVertex {
    Point pos;
    float u,v;
    uint8_t r,g,b,a;
    unsigned bone;
    std::array<int8_t,4> normal;
};
static_assert(sizeof(MeshVertex)==32);
struct Scene {
    DirectX::XMFLOAT4 eyeNear, angles, projection, depthParams, fog;
    DirectX::XMFLOAT4 material[1024],lightColor[3],lightDir[3];
};
struct PoseBuffer { DirectX::XMFLOAT4X4 bones[1024]; };
static_assert(sizeof(PoseBuffer)==65536);
struct Batch { unsigned texture, first, count; MaterialPass pass; };
}

struct GpuField::State {
    int worldCell=-1;
    bool gawLanded=false, gawFlight=false;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11PixelShader> effectPixel;
    ComPtr<ID3D11BlendState> effectBlend,additiveBlend;
    ComPtr<ID3D11RenderTargetView> color;
    ComPtr<ID3D11Texture2D> multisampled, resolved;
    DXGI_FORMAT format{};
    ComPtr<ID3D11DepthStencilView> depth;
    ComPtr<ID3D11DepthStencilState> depthState,readOnlyDepth;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11VertexShader> vertex;
    ComPtr<ID3D11PixelShader> pixel;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> constants,poses;
    ComPtr<ID3D11CommandList> draws;
    D3D11_VIEWPORT viewport{};
    unsigned area = 0;

    State(SDL_Renderer* renderer, SDL_Texture* target) {
        device = static_cast<ID3D11Device*>(SDL_GetPointerProperty(SDL_GetRendererProperties(renderer),
                       SDL_PROP_RENDERER_D3D11_DEVICE_POINTER,nullptr));
        auto* texture = static_cast<ID3D11Texture2D*>(SDL_GetPointerProperty(SDL_GetTextureProperties(target),
                       SDL_PROP_TEXTURE_D3D11_TEXTURE_POINTER,nullptr));
        if (!device || !texture) throw std::runtime_error("SDL did not expose a D3D11 target");
        ComPtr<IDXGIDevice> dxgi;
        ComPtr<IDXGIAdapter> adapter;
        DXGI_ADAPTER_DESC desc{};
        hr(device.As(&dxgi),"Query DXGI");
        hr(dxgi->GetAdapter(&adapter),"Find GPU");
        hr(adapter->GetDesc(&desc),"Identify GPU");
        char name[512]{};
        WideCharToMultiByte(CP_UTF8,0,desc.Description,-1,name,sizeof name,nullptr,nullptr);
        std::cout << "D3D11 adapter: " << name << "\n";
        device->GetImmediateContext(&context);
        D3D11_TEXTURE2D_DESC descColor{};
        texture->GetDesc(&descColor);
        format=descColor.Format;
        UINT samples=prefs::current.samples;
        while (samples>1) {
            UINT c=0,z=0;
            device->CheckMultisampleQualityLevels(format,samples,&c);
            device->CheckMultisampleQualityLevels(DXGI_FORMAT_D32_FLOAT,samples,&z);
            descColor.SampleDesc={samples,0};
            descColor.BindFlags=D3D11_BIND_RENDER_TARGET;
            descColor.MiscFlags=0;
            if (c && z && SUCCEEDED(device->CreateTexture2D(&descColor,nullptr,&multisampled))) {
                resolved=texture;
                break;
            }
            samples/=2;
        }
        hr(device->CreateRenderTargetView(multisampled ? multisampled.Get() : texture,nullptr,&color),"Create field target");
        std::cout<<"Field sampling: "<<samples<<"x, "<<(prefs::current.linear?"bilinear":"nearest")<<"\n";
        viewport.Width = float(target->w);
        viewport.Height = float(target->h);
        viewport.MaxDepth = 1;
        D3D11_TEXTURE2D_DESC d{};
        d.Width=target->w; d.Height=target->h; d.MipLevels=d.ArraySize=1; d.SampleDesc.Count=samples;
        d.Format=DXGI_FORMAT_D32_FLOAT; d.BindFlags=D3D11_BIND_DEPTH_STENCIL;
        ComPtr<ID3D11Texture2D> z;
        hr(device->CreateTexture2D(&d,nullptr,&z),"Create depth buffer");
        hr(device->CreateDepthStencilView(z.Get(),nullptr,&depth),"Create depth view");
        D3D11_DEPTH_STENCIL_DESC ds{};
        ds.DepthEnable=TRUE; ds.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL; ds.DepthFunc=D3D11_COMPARISON_GREATER;
        hr(device->CreateDepthStencilState(&ds,&depthState),"Create depth state");
        ds.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;
        hr(device->CreateDepthStencilState(&ds,&readOnlyDepth),"Create masked depth state");
        D3D11_RASTERIZER_DESC rs{};
        rs.MultisampleEnable=samples>1;
        rs.FillMode=D3D11_FILL_SOLID; rs.CullMode=D3D11_CULL_NONE; rs.DepthClipEnable=TRUE;
        hr(device->CreateRasterizerState(&rs,&raster),"Create rasterizer");
        D3D11_SAMPLER_DESC ss{};
        ss.Filter=prefs::current.linear ? D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT : D3D11_FILTER_MIN_MAG_MIP_POINT;
        ss.AddressU=ss.AddressV=ss.AddressW=D3D11_TEXTURE_ADDRESS_WRAP;
        ss.ComparisonFunc=D3D11_COMPARISON_NEVER; ss.MaxAnisotropy=1;
        hr(device->CreateSamplerState(&ss,&sampler),"Create sampler");
        auto vs=compile("vs","vs_5_0"), ps=compile("ps","ps_5_0");
        hr(device->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&vertex),"Vertex shader");
        hr(device->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&pixel),"Pixel shader");
        auto fx=compile("marker","ps_5_0");
        hr(device->CreatePixelShader(fx->GetBufferPointer(),fx->GetBufferSize(),nullptr,&effectPixel),"Effect shader");
        D3D11_BLEND_DESC blend{};
        auto& rt=blend.RenderTarget[0];
        rt.BlendEnable=TRUE;
        rt.SrcBlend=D3D11_BLEND_SRC_ALPHA; rt.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;
        rt.BlendOp=rt.BlendOpAlpha=D3D11_BLEND_OP_ADD;
        rt.SrcBlendAlpha=D3D11_BLEND_ONE; rt.DestBlendAlpha=D3D11_BLEND_INV_SRC_ALPHA;
        rt.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
        hr(device->CreateBlendState(&blend,&effectBlend),"Effect blending");
        rt.DestBlend=D3D11_BLEND_ONE;
        hr(device->CreateBlendState(&blend,&additiveBlend),"Additive effect blending");
        D3D11_INPUT_ELEMENT_DESC elements[]{
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"COLOR",0,DXGI_FORMAT_R8G8B8A8_UNORM,0,20,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"BLENDINDICES",0,DXGI_FORMAT_R32_UINT,0,24,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"NORMAL",0,DXGI_FORMAT_R8G8B8A8_SNORM,0,28,D3D11_INPUT_PER_VERTEX_DATA,0}};
        hr(device->CreateInputLayout(elements,5,vs->GetBufferPointer(),vs->GetBufferSize(),&layout),"Vertex format");
        D3D11_BUFFER_DESC cb{};
        cb.ByteWidth=sizeof(Scene); cb.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        hr(device->CreateBuffer(&cb,nullptr,&constants),"Camera and material buffer");
        // A full TN03 cast exceeds the old shared constant buffer. D3D11 permits 64 KiB per slot.
        cb.ByteWidth=sizeof(PoseBuffer);
        hr(device->CreateBuffer(&cb,nullptr,&poses),"Pose buffer");
    }

    // Record once per room. The command list owns references to the immutable
    // mesh and textures. Only camera and bone constants change each frame.
    void upload(const Room& room) {
        std::vector<MeshVertex> mesh;
        std::vector<Batch> batches;
        auto add = [&](const Triangle& t, unsigned bone,MaterialPass pass={}) {
            bool suit=bone && !pass.vertexColor;
            if (batches.empty() || batches.back().texture != t.texture || batches.back().pass!=pass)
                batches.push_back({t.texture,unsigned(mesh.size()),0,pass});
            batches.back().count += 3;
            for (auto* v : {&t.a,&t.b,&t.c})
                mesh.push_back({v->p,v->u,v->v,uint8_t(suit?225:v->r),uint8_t(suit?225:v->g),
                                uint8_t(suit?225:v->b),v->alpha,v->joint ? v->joint : bone,v->normal});
        };
        for (auto& t : room.triangles) add(t,0);
        for (auto& part : room.suit) {
            if (unsigned(part.bone)>=room.rig.size()) throw std::runtime_error("Unknown suit bone");
            for (auto& t : part.triangles) add(t,part.bone+1,part.pass);
        }
        for(auto& part:room.flares) for(auto& t:part.triangles) add(t,0,part.pass);
        D3D11_BUFFER_DESC vb{};
        vb.ByteWidth=UINT(mesh.size()*sizeof(MeshVertex)); vb.Usage=D3D11_USAGE_IMMUTABLE;
        vb.BindFlags=D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA data{mesh.data(),0,0};
        ComPtr<ID3D11Buffer> vertices;
        hr(device->CreateBuffer(&vb,&data,&vertices),"Upload field mesh");
        std::vector<ComPtr<ID3D11ShaderResourceView>> views(room.textures.size());
        for (size_t i=0;i<views.size();++i) {
            auto& image=room.textures[i];
            D3D11_TEXTURE2D_DESC d{};
            d.Width=image.width; d.Height=image.height; d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
            d.Format=DXGI_FORMAT_R8G8B8A8_UNORM; d.Usage=D3D11_USAGE_IMMUTABLE; d.BindFlags=D3D11_BIND_SHADER_RESOURCE;
            D3D11_SUBRESOURCE_DATA src{image.rgba.data(),image.width*4,0};
            ComPtr<ID3D11Texture2D> tex;
            hr(device->CreateTexture2D(&d,&src,&tex),"Upload field texture");
            hr(device->CreateShaderResourceView(tex.Get(),nullptr,&views[i]),"Create texture view");
        }
        ComPtr<ID3D11DeviceContext> cmd;
        hr(device->CreateDeferredContext(0,&cmd),"Create room command context");
        cmd->OMSetRenderTargets(1,color.GetAddressOf(),depth.Get());
        float background[]{0,0,0,room.transparentBackground?0.f:1.f};
        for(int i=0;i<3;++i) background[i]=room.background[i]/255.f;
        cmd->ClearRenderTargetView(color.Get(),background);
        cmd->ClearDepthStencilView(depth.Get(),D3D11_CLEAR_DEPTH,0,0);
        cmd->OMSetDepthStencilState(depthState.Get(),0);
        cmd->RSSetViewports(1,&viewport);
        cmd->RSSetState(raster.Get());
        unsigned stride=sizeof(MeshVertex), offset=0;
        cmd->IASetVertexBuffers(0,1,vertices.GetAddressOf(),&stride,&offset);
        cmd->IASetInputLayout(layout.Get());
        cmd->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmd->VSSetShader(vertex.Get(),nullptr,0);
        cmd->VSSetConstantBuffers(0,1,constants.GetAddressOf());
        cmd->PSSetConstantBuffers(0,1,constants.GetAddressOf());
        cmd->VSSetConstantBuffers(1,1,poses.GetAddressOf());
        cmd->PSSetShader(pixel.Get(),nullptr,0);
        cmd->PSSetSamplers(0,1,sampler.GetAddressOf());
        MaterialPass active{};
        for (auto& batch : batches) {
            auto pass=batch.pass;
            if (pass!=active) {
                cmd->PSSetShader(pass.alpha?effectPixel.Get():pixel.Get(),nullptr,0);
                auto blend=pass.additive?additiveBlend.Get():effectBlend.Get();
                cmd->OMSetBlendState(pass.alpha?blend:nullptr,nullptr,0xffffffff);
                cmd->OMSetDepthStencilState(pass.noDepthWrite?readOnlyDepth.Get():depthState.Get(),0);
                active=pass;
            }
            cmd->PSSetShaderResources(0,1,views.at(batch.texture).GetAddressOf());
            cmd->Draw(batch.count,batch.first);
        }
        if (multisampled) {
            cmd->OMSetRenderTargets(0,nullptr,nullptr);
            cmd->ResolveSubresource(resolved.Get(),0,multisampled.Get(),0,format);
        }
        hr(cmd->FinishCommandList(FALSE,draws.ReleaseAndGetAddressOf()),"Record room draws");
        area=room.area;
        std::cout << "GPU area " << area << ": " << mesh.size()/3 << " triangles, " << batches.size() << " batches\n";
    }
};

GpuField::GpuField(SDL_Renderer* r, SDL_Texture* target) : state(std::make_unique<State>(r,target)) {}
GpuField::~GpuField() = default;
// Used only by the opt-in benchmark. Normal rendering never waits on a readback.
void GpuField::waitForBenchmark() {
    D3D11_QUERY_DESC desc{D3D11_QUERY_EVENT,0};
    ComPtr<ID3D11Query> done;
    hr(state->device->CreateQuery(&desc,&done),"Create benchmark fence");
    state->context->End(done.Get());
    state->context->Flush();
    const auto deadline = SDL_GetTicks()+10000;
    HRESULT result;
    while ((result=state->context->GetData(done.Get(),nullptr,0,D3D11_ASYNC_GETDATA_DONOTFLUSH)) == S_FALSE) {
        if (SDL_GetTicks() >= deadline) throw std::runtime_error("GPU benchmark timed out");
        SwitchToThread();
    }
    hr(result,"GPU benchmark fence");
}

void GpuField::draw(SDL_Renderer* renderer, const Room& room, Point eye, float angle, float pitch,
                    float focal, float nearClip, float farClip, std::span<const DirectX::XMMATRIX> bones,unsigned tick,bool cinematic) {
    Scene scene{};
    PoseBuffer pose{};
    if (bones.size()>std::size(pose.bones)) throw std::runtime_error("Too many field bones");
    if (state->area != room.area || state->worldCell!=room.worldCell || state->gawLanded!=room.gawLanded || state->gawFlight!=room.gawFlight) state->upload(room);
    for(int i=0;i<3;++i) {
        auto [c,d]=room.lights[i];
        scene.lightColor[i]={c.x,c.y,c.z,c.x+c.y+c.z};
        scene.lightDir[i]={d.x,d.y,d.z,0};
    }
    // Cinematics put the entire set on bones. Both the hardware depth
    // range and the user clip plane must admit the camera's near distance.
    scene.depthParams={cinematic?std::min(nearClip,.3f):.3f,cinematic?nearClip:.3f,0,0};
    if(room.fog.enabled()) {
        auto& f=room.fog;
        scene.depthParams.z=f.start;
        scene.fog={f.color[0]/255.f,f.color[1]/255.f,f.color[2]/255.f,1.f/(f.end-f.start)};
    }
    scene.eyeNear={eye.x,eye.y,eye.z,nearClip};
    scene.angles={std::cos(angle),std::sin(angle),std::cos(pitch),std::sin(pitch)};
    const float yScale = focal / 192.f;
    scene.projection={yScale * (state->viewport.Height / state->viewport.Width), yScale, farClip, 0};
    for (size_t i=0;i<bones.size();++i) DirectX::XMStoreFloat4x4(&pose.bones[i],bones[i]);
    if(!room.sceneOpacity.empty()) {
        if(room.sceneOpacity.size()>std::size(scene.material)) throw std::runtime_error("Too many scene materials");
        scene.projection.w=1;
        for(size_t i=0;i<room.sceneOpacity.size();++i) scene.material[i]={0,room.sceneOpacity[i],room.sceneUOffset.empty()?0.f:room.sceneUOffset.at(i),0};
    }
    if(!room.effects.empty()) {
        if(room.rig.size()>std::size(scene.material)) throw std::runtime_error("Too many field materials");
        scene.projection.w=1;
        for(size_t i=0;i<room.rig.size();++i) {
            auto& bone=room.rig.at(i);
            scene.material[i]={bone.vOffset(tick),bone.opacity(tick),0,0};
        }
    }
    if (!SDL_FlushRenderer(renderer)) throw std::runtime_error(SDL_GetError());
    state->worldCell=room.worldCell;
    state->gawLanded=room.gawLanded;
    state->gawFlight=room.gawFlight;
    state->context->UpdateSubresource(state->constants.Get(),0,nullptr,&scene,0,0);
    state->context->UpdateSubresource(state->poses.Get(),0,nullptr,&pose,0,0);
    // Restore SDL's bindings before it composites the field, text, and HUD.
    state->context->ExecuteCommandList(state->draws.Get(),TRUE);
}
}
