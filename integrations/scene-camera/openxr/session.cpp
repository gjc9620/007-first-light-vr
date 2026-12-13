// SPDX-License-Identifier: GPL-3.0-or-later
#define XR_USE_GRAPHICS_API_D3D12
#define XR_USE_PLATFORM_WIN32
#include "session.hpp"
#include <openxr/openxr_platform.h>
#include "recenter.hpp"
#include <Xinput.h>
#include <wrl/client.h>
#include <cstring>
#include <format>
#include <vector>

namespace flvr::oxr {
namespace {
using Microsoft::WRL::ComPtr;
void require(XrResult r,const char* call){
    if(XR_FAILED(r)||r==XR_SESSION_LOSS_PENDING)
        throw std::runtime_error(std::format("OpenXR {} ({})",call,int(r)));
}
constexpr auto stereo=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
constexpr XrPosef identity{{0,0,0,1},{0,0,0}};
struct Images {
    XrSwapchain chain{};
    DXGI_FORMAT format{};
    uint32_t width{},height{};
    std::vector<BlitTarget> targets;
    void reset() noexcept {
        targets.clear();
        if(chain)xrDestroySwapchain(chain);
        chain=XR_NULL_HANDLE;
    }
    void init(XrSession session,uint32_t w,uint32_t h,DXGI_FORMAT fmt,Blitter& blit){
        width=w;height=h;format=fmt;
        XrSwapchainCreateInfo info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        info.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
        info.format=fmt;info.width=w;info.height=h;
        info.sampleCount=info.faceCount=info.mipCount=info.arraySize=1;
        require(xrCreateSwapchain(session,&info,&chain),"create swapchain");
        uint32_t n{};
        require(xrEnumerateSwapchainImages(chain,0,&n,nullptr),"image count");
        if(!n||n>64)throw std::runtime_error("OpenXR invalid image count");
        std::vector<XrSwapchainImageD3D12KHR> textures(n,{XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR});
        require(xrEnumerateSwapchainImages(chain,n,&n,
            reinterpret_cast<XrSwapchainImageBaseHeader*>(textures.data())),"enumerate D3D12 images");
        if(n!=textures.size())throw std::runtime_error("OpenXR image count changed");
        std::vector<ID3D12Resource*> resources;
        resources.reserve(n);
        for(const auto& image:textures)resources.push_back(image.texture);
        targets=blit.prepare_targets(resources,fmt);
    }
    XrSwapchainSubImage sub() const {
        return {chain,{{0,0},{int32_t(width),int32_t(height)}},0};
    }
};
struct Acquired {
    XrSwapchain ready{};
    Acquired()=default;
    Acquired(const Acquired&)=delete;
    const BlitTarget& get(Images& source,const std::stop_token& stop){
        uint32_t index{};
        XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
        require(xrAcquireSwapchainImage(source.chain,&acquire,&index),"acquire image");
        XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
        // XR_TIMEOUT_EXPIRED leaves this particular acquisition pending. Wait
        // again on that image, or tear the session down without releasing it.
        wait.timeout=50000000;
        XrResult r{};
        for(unsigned i=0;i<40;++i){
            r=xrWaitSwapchainImage(source.chain,&wait);
            if(r!=XR_TIMEOUT_EXPIRED||stop.stop_requested())break;
        }
        require(r,"wait image");
        if(r!=XR_SUCCESS)throw std::runtime_error("OpenXR image unavailable");
        ready=source.chain;
        return source.targets.at(index);
    }
    XrResult release() noexcept {
        if(!ready)return XR_SUCCESS;
        XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        auto swap=ready;ready=XR_NULL_HANDLE;
        return xrReleaseSwapchainImage(swap,&release);
    }
    ~Acquired(){release();}
};
}

struct Session::Impl {
    std::stop_token stop;
    XrInstance instance{};
    XrSystemId system{};
    XrSession session{};
    XrSpace view{},local{};
    XrSessionState state{XR_SESSION_STATE_UNKNOWN};
    XrFrameState frame{XR_TYPE_FRAME_STATE};
    XrView views[2]{{XR_TYPE_VIEW},{XR_TYPE_VIEW}};
    Images pair[2],menu;
    DXGI_FORMAT menuFormat{};
    XrSystemGraphicsProperties limits{};
    XrPosef screenPose{identity};
    bool running{},begun{},valid{},placed{},hasPair{},hasMenu{},keyDown{},wasFocused{};
    std::string description;
    std::unique_ptr<Blitter> blit;
    RecenterButtons buttons;
    PendingCenter pending;

    ~Impl(){
        if(begun)try{finish(Layer::none);}catch(...){}
        if(session&&running)xrRequestExitSession(session);
        if(blit)try{blit->drain();}catch(...){}
        blit.reset();
        menu.reset();pair[1].reset();pair[0].reset();
        if(view)xrDestroySpace(view);
        if(local)xrDestroySpace(local);
        if(session)xrDestroySession(session);
        if(instance)xrDestroyInstance(instance);
    }
    void init(ID3D12CommandQueue* q){
        ComPtr<ID3D12Device> dev;
        if(!q||q->GetDesc().Type!=D3D12_COMMAND_LIST_TYPE_DIRECT||FAILED(q->GetDevice(IID_PPV_ARGS(&dev))))
            throw std::runtime_error("OpenXR requires a D3D12 direct queue");
        XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
        std::strcpy(ci.applicationInfo.applicationName,"First Light VR");
        ci.applicationInfo.applicationVersion=1;
        ci.applicationInfo.apiVersion=XR_MAKE_VERSION(1,0,0);
        const char* ext=XR_KHR_D3D12_ENABLE_EXTENSION_NAME;
        ci.enabledExtensionCount=1;ci.enabledExtensionNames=&ext;
        require(xrCreateInstance(&ci,&instance),"create instance / XR_KHR_D3D12_enable");
        XrInstanceProperties props{XR_TYPE_INSTANCE_PROPERTIES};
        require(xrGetInstanceProperties(instance,&props),"runtime name");
        XrSystemGetInfo systemInfo{XR_TYPE_SYSTEM_GET_INFO};
        systemInfo.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
        require(xrGetSystem(instance,&systemInfo,&system),"HMD unavailable");
        XrSystemProperties properties{XR_TYPE_SYSTEM_PROPERTIES};
        require(xrGetSystemProperties(instance,system,&properties),"system limits");
        limits=properties.graphicsProperties;
        if(!limits.maxSwapchainImageWidth||!limits.maxSwapchainImageHeight||!limits.maxLayerCount)
            throw std::runtime_error("OpenXR missing color layer support");
        PFN_xrGetD3D12GraphicsRequirementsKHR graphics{};
        require(xrGetInstanceProcAddr(instance,"xrGetD3D12GraphicsRequirementsKHR",
            reinterpret_cast<PFN_xrVoidFunction*>(&graphics)),"resolve D3D12 requirements");
        if(!graphics)throw std::runtime_error("Missing OpenXR D3D12 entry point");
        XrGraphicsRequirementsD3D12KHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D12_KHR};
        require(graphics(instance,system,&req),"D3D12 requirements");
        const auto luid=dev->GetAdapterLuid();
        if(req.adapterLuid.HighPart!=luid.HighPart||req.adapterLuid.LowPart!=luid.LowPart)
            throw std::runtime_error("OpenXR HMD and game use different GPUs");
        D3D12_FEATURE_DATA_FEATURE_LEVELS levels{1,&req.minFeatureLevel};
        if(FAILED(dev->CheckFeatureSupport(D3D12_FEATURE_FEATURE_LEVELS,&levels,sizeof(levels)))||
           levels.MaxSupportedFeatureLevel<req.minFeatureLevel)
            throw std::runtime_error("OpenXR requires a higher D3D feature level");
        uint32_t count{};
        XrViewConfigurationView sizes[2]{{XR_TYPE_VIEW_CONFIGURATION_VIEW},{XR_TYPE_VIEW_CONFIGURATION_VIEW}};
        require(xrEnumerateViewConfigurationViews(instance,system,stereo,2,&count,sizes),"stereo views");
        if(count!=2)throw std::runtime_error("OpenXR needs two primary stereo views");
        XrGraphicsBindingD3D12KHR binding{XR_TYPE_GRAPHICS_BINDING_D3D12_KHR};
        binding.device=dev.Get();binding.queue=q;
        XrSessionCreateInfo create{XR_TYPE_SESSION_CREATE_INFO,&binding};
        create.systemId=system;
        require(xrCreateSession(instance,&create,&session),"create session");
        XrReferenceSpaceCreateInfo space{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
        space.poseInReferenceSpace=identity;
        space.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_LOCAL;
        require(xrCreateReferenceSpace(session,&space,&local),"LOCAL space");
        space.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_VIEW;
        require(xrCreateReferenceSpace(session,&space,&view),"VIEW space");
        require(xrEnumerateSwapchainFormats(session,0,&count,nullptr),"format count");
        if(count==0||count>4096)throw std::runtime_error("Invalid OpenXR format count");
        std::vector<int64_t> formats(count);
        require(xrEnumerateSwapchainFormats(session,count,&count,formats.data()),"formats");
        auto supports=[&](DXGI_FORMAT f){return std::find(formats.begin(),formats.end(),f)!=formats.end();};
        auto fp=DXGI_FORMAT_R16G16B16A16_FLOAT;
        menuFormat=supports(DXGI_FORMAT_R8G8B8A8_UNORM_SRGB)?DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
            supports(DXGI_FORMAT_B8G8R8A8_UNORM_SRGB)?DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:fp;
        const auto color=supports(fp)?fp:menuFormat;
        if(!supports(color))throw std::runtime_error("OpenXR requires an sRGB or FLOAT color swapchain");
        blit=std::make_unique<Blitter>(q);
        for(unsigned i=0;i<2;++i){
            auto& s=sizes[i];
            const auto w=s.recommendedImageRectWidth,h=s.recommendedImageRectHeight;
            if(!w||!h||w>16384||h>16384||w>s.maxImageRectWidth||h>s.maxImageRectHeight)
                throw std::runtime_error("Invalid OpenXR recommendation");
            pair[i].init(session,w,h,color,*blit);
        }
        description=std::format("OpenXR {} recommended={}x{}/{}x{} colorFormat={}",props.runtimeName,
            pair[0].width,pair[0].height,pair[1].width,pair[1].height,int(color));
    }

    void events(){
        for(;;){
            XrEventDataBuffer event{XR_TYPE_EVENT_DATA_BUFFER};
            auto result=xrPollEvent(instance,&event);
            if(result==XR_EVENT_UNAVAILABLE)return;
            require(result,"poll events");
            if(event.type==XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING)throw std::runtime_error("OpenXR instance lost");
            if(event.type==XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING)placed=false;
            if(event.type!=XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED)continue;
            const auto& change=reinterpret_cast<XrEventDataSessionStateChanged&>(event);
            if(change.session!=session)continue;
            state=change.state;
            if(state!=XR_SESSION_STATE_FOCUSED){
                buttons={};pending={};wasFocused=false;
            }
            if(state==XR_SESSION_STATE_READY&&!running){
                XrSessionBeginInfo b{XR_TYPE_SESSION_BEGIN_INFO};
                b.primaryViewConfigurationType=stereo;
                require(xrBeginSession(session,&b),"begin session");running=true;
            }else if(state==XR_SESSION_STATE_STOPPING&&running){
                require(xrEndSession(session),"end session");running=false;
                placed=hasPair=hasMenu=false;
            }else if(state==XR_SESSION_STATE_EXITING||state==XR_SESSION_STATE_LOSS_PENDING){
                throw std::runtime_error("OpenXR session exiting");
            }
        }
    }
    void center(){
        DWORD pid{};GetWindowThreadProcessId(GetForegroundWindow(),&pid);
        const bool active=state==XR_SESSION_STATE_FOCUSED&&pid==GetCurrentProcessId();
        const bool key=active&&(GetAsyncKeyState(VK_F8)&0x8000)!=0;
        const bool pressed=key&&!keyDown&&wasFocused;keyDown=key;wasFocused=active;
        const uint64_t now=GetTickCount64();
        const bool pad=buttons.poll(active,now,[](DWORD i)->std::optional<bool>{
            XINPUT_STATE s{};
            if(XInputGetState(i,&s)!=ERROR_SUCCESS)return {};
            return (s.Gamepad.wButtons&XINPUT_GAMEPAD_LEFT_THUMB)!=0;
        });
        pending.update(placed,active,pressed||pad,now,[&]{
            XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};
            require(xrLocateSpace(view,local,frame.predictedDisplayTime,&location),"locate theatre");
            constexpr auto mask=XR_SPACE_LOCATION_ORIENTATION_VALID_BIT|XR_SPACE_LOCATION_POSITION_VALID_BIT;
            if((location.locationFlags&mask)!=mask)return false;
            const auto [x,y,z,w]=location.pose.orientation;
            const auto t=location.pose.position;
            auto pos=upright_screen(2*(x*z+y*w),1-2*(x*x+y*y),t.x,t.y,t.z);
            if(!pos)return false;
            float angle=.5f*std::atan2(pos->x,pos->z);
            screenPose={{0,std::sin(angle),0,std::cos(angle)},{pos->tx,pos->ty,pos->tz}};
            placed=true;
            return true;
        });
    }
    Frame begin(){
        if(begun)throw std::logic_error("OpenXR unfinished frame");
        events();Frame result{};
        if(!running||stop.stop_requested())return result;
        XrFrameWaitInfo wait{XR_TYPE_FRAME_WAIT_INFO};
        require(xrWaitFrame(session,&wait,&frame),"wait frame");
        XrFrameBeginInfo begin{XR_TYPE_FRAME_BEGIN_INFO};
        require(xrBeginFrame(session,&begin),"begin frame");
        result.begun=begun=true;valid=false;
        result.focused=state==XR_SESSION_STATE_FOCUSED;
        result.period=frame.predictedDisplayPeriod;
        if(!frame.shouldRender)return result;
        result.render=true;
        center();
        XrViewLocateInfo locate{XR_TYPE_VIEW_LOCATE_INFO};
        locate.viewConfigurationType=stereo;locate.displayTime=frame.predictedDisplayTime;locate.space=view;
        XrViewState flags{XR_TYPE_VIEW_STATE};uint32_t n{};
        require(xrLocateViews(session,&locate,&flags,2,&n,views),"locate stereo views");
        constexpr auto mask=XR_VIEW_STATE_ORIENTATION_VALID_BIT|XR_VIEW_STATE_POSITION_VALID_BIT;
        result.tracking=valid=n==2&&(flags.viewStateFlags&mask)==mask&&
            headset(views,std::max(pair[0].width,pair[1].width),std::max(pair[0].height,pair[1].height),result.optics);
        return result;
    }
    Layer finish(Layer layer){
        if(!begun)throw std::logic_error("OpenXR frame not begun");
        XrFrameEndInfo e{XR_TYPE_FRAME_END_INFO};
        e.displayTime=frame.predictedDisplayTime;
        e.environmentBlendMode=XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        XrCompositionLayerProjectionView pv[2]{{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW},{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}};
        XrCompositionLayerProjection scene{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
        XrCompositionLayerQuad quad{XR_TYPE_COMPOSITION_LAYER_QUAD};
        const XrCompositionLayerBaseHeader* submitted{};
        if(frame.shouldRender&&layer==Layer::projection&&valid&&hasPair){
            scene.space=view;scene.views=pv;scene.viewCount=2;
            for(unsigned i=0;i<2;++i){
                pv[i].pose=views[i].pose;pv[i].fov=views[i].fov;pv[i].subImage=pair[i].sub();
            }
            submitted=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&scene);
        }else if(frame.shouldRender&&layer==Layer::theatre&&hasMenu&&placed){
            quad.space=local;quad.eyeVisibility=XR_EYE_VISIBILITY_BOTH;quad.pose=screenPose;
            quad.size={3.2f,3.2f*menu.height/menu.width};quad.subImage=menu.sub();
            submitted=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&quad);
        }
        if(submitted){e.layerCount=1;e.layers=&submitted;}
        begun=false;require(xrEndFrame(session,&e),"end frame");
        return submitted?layer:Layer::none;
    }
};

Session::Session(ID3D12CommandQueue* q,std::stop_token stop):p(std::make_unique<Impl>()){
    p->stop=std::move(stop);p->init(q);
}
void Session::request_exit() noexcept{xrRequestExitSession(p->session);}
Session::~Session()=default;
std::string Session::description() const{return p->description;}
bool Session::can_copy() const{return p->blit->available();}
Frame Session::begin(){return p->begin();}
Layer Session::end(Layer layer){return p->finish(layer);}
bool Session::eyes(ID3D12Resource* l,ID3D12Resource* r,const std::array<vr::VRTextureBounds_t,2>& bounds,
                   ProducerPoint producer){
    if(!p->begun||!p->valid||!p->frame.shouldRender||!l||!r||l==r||!can_copy())return false;
    p->hasPair=false;Acquired got[2];Blit b[2]{};
    for(unsigned i=0;i<2;++i){
        if(p->stop.stop_requested())return false;
        auto uv=bounds[i];
        const auto& target=got[i].get(p->pair[i],p->stop);
        b[i]={i?r:l,target.resource(),p->pair[i].format,uv.uMin,uv.vMin,uv.uMax,uv.vMax,false,&target};
    }
    if(p->stop.stop_requested())return false;
    try{p->blit->render(b,producer);}catch(const BlitBusy&){return false;}
    for(auto& item:got)require(item.release(),"release eye");
    p->hasPair=true;return true;
}
bool Session::screen(ID3D12Resource* image){
    if(!p->begun||!p->frame.shouldRender||!image||!can_copy())return false;
    auto d=image->GetDesc();
    auto& menu=p->menu;
    p->hasMenu=false;
    if(!d.Width||!d.Height)return false;
    const double scale=std::min({1.,double(p->limits.maxSwapchainImageWidth)/d.Width,
                                   double(p->limits.maxSwapchainImageHeight)/d.Height});
    const auto width=std::max(1u,UINT(std::lround(d.Width*scale)));
    const auto height=std::max(1u,UINT(std::lround(d.Height*scale)));
    if(!menu.chain||menu.width!=width||menu.height!=height){
        p->blit->drain();menu.reset();menu.init(p->session,width,height,p->menuFormat,*p->blit);
    }
    Acquired got;
    const auto& target=got.get(menu,p->stop);
    Blit b{image,target.resource(),menu.format,0,0,1,1,true,&target};
    try{p->blit->render({&b,1});}catch(const BlitBusy&){return false;}
    require(got.release(),"release theatre");
    p->hasMenu=true;return true;
}
} // namespace flvr::oxr
