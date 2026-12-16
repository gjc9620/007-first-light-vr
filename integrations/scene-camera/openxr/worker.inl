// SPDX-License-Identifier: GPL-3.0-or-later
// Part of Stream::Impl. The OpenXR session owns both layers. No secondary
// overlay application, desktop capture or second XR session is involved.
bool openXR{};
RenderResolution xrResolution{};
std::atomic_bool xrHud{true};
uint64_t xrHudFrames{};
std::stop_source stopXR;
ComPtr<ID3D12CommandQueue> xrQueue;
oxr::MenuQueue menu;
bool wantMenu{true};
uint64_t menuSkipped{},quadFrames{},quadSerial{},repeatFrames{},xrPeriod{},xrIdle{};
uint64_t xrBypassedConversions{};
uint64_t xrManualCenters{};
HeadSample tracked{},lastRenderedHead{};
uint32_t sourceWidth{},sourceHeight{};

bool needsPrimaryLocked() const {
    return xrHud.load()||!xrQueue||wantMenu||!selected||routing.hold||!content.active();
}

void primary(const ReferenceFrame& frame,uint64_t serial){
    if(!openXR||!frame.queue||!frame.swap)return;
    std::unique_lock g(lock,std::try_to_lock);
    if(!g||stopping)return;
    try {
        if(!xrQueue){
            auto queue=flvr::gpu::native_direct_queue(frame.queue);
            // The new worker takes lock before reading xrQueue. A failed
            // thread constructor leaves the next Present free to retry.
            if(!worker.joinable())worker=std::thread([this]{runXR();});
            xrQueue=std::move(queue);
        }
        if(needsPrimaryLocked()){
            auto q=flvr::gpu::native_direct_queue(frame.queue);
            if(q.Get()!=xrQueue.Get())throw std::runtime_error("OpenXR presentation queue changed");
            if(!menu.offer(q.Get(),frame.swap,serial))++menuSkipped;
        }
    }catch(const std::exception& e){
        info=std::string("OpenXR menu: ")+e.what();
        notice(timing::Kind::error);
    }
}

void runXR() noexcept {
    using oxr::Layer;
    unsigned retries{};
    for(;;){
        ComPtr<ID3D12CommandQueue> q;
        {
            std::lock_guard g(lock);
            if(stopping)return;
            q=xrQueue;info="starting OpenXR";++initAttempts;
        }
        try{
            oxr::Session xr(q.Get(),stopXR.get_token(),xrResolution);
            // The callback is destroyed before xr, even during exception unwinding.
            std::stop_callback exitSession(stopXR.get_token(),[&xr]{xr.request_exit();});
            const auto description="ready "+xr.description();
            ComPtr<ID3D12Device> device;
            check(q->GetDevice(IID_PPV_ARGS(&device)),"OpenXR device");
            uint64_t lastPairAt{},pairRevision{},lastMenuAt{},menuSerial{},menuRevision{};
            uint64_t projectionToken{};
            {std::lock_guard g(lock);++opens;info=description;retryMs=0;lastInitError=0;}
            for(;;){
                ComPtr<ID3D12CommandQueue> prepare;
                {
                    std::lock_guard g(lock);
                    if(stopping)break;
                    if(!gpu&&native&&!failed)prepare=native;
                }
                if(prepare){
                    ComPtr<ID3D12Device> d;
                    check(prepare->GetDevice(IID_PPV_ARGS(&d)),"eye queue device");
                    if(d.Get()!=device.Get())throw std::runtime_error("OpenXR and stereo must use the same game device");
                    auto next=std::make_unique<Gpu>(prepare.Get(),nullptr,trace!=nullptr);
                    if(q.Get()!=next->queue.Get())
                        check(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&next->xrReadComplete)),
                              "OpenXR read fence");
                    std::lock_guard g(lock);
                    if(!initialDensityBudget)initialDensityBudget=next->densityBudget;
                    gpu=std::move(next);
                }
                const auto poseBegin=trace?timing::now_ns():0;
                const auto frame=xr.begin(selected.load()!=0);
                const auto poseEnd=trace?timing::now_ns():0;
                if(!frame.begun){
                    std::unique_lock g(lock);
                    lastPairAt=lastMenuAt=0;wantMenu=true;ResetEvent(gate);
                    cv.wait_for(g,std::chrono::milliseconds(10),[&]{return stopping;});
                    continue;
                }
                retries=0;
                if(!frame.render){
                    xr.end(Layer::none);
                    std::lock_guard g(lock);++xrIdle;ResetEvent(gate);lastPairAt=0;wantMenu=true;
                    continue;
                }
                // Keep the last *released* XR images intact under backpressure.
                const bool canCopy=xr.can_copy();
                Slot* chosen{};oxr::MenuImage screen{};
                Layer requested=Layer::none;
                uint64_t ticket{},now=GetTickCount64();
                {
                    std::lock_guard g(lock);
                    xrPeriod=frame.period;
                    xrManualCenters=frame.manualCenters;
                    tracked=frame.head;
                    ticket=revision;
                    if(gpu&&!failed){
                        session=true;sessionEpoch=selected.load();sessionRevision=ticket;
                        if(frame.tracking){
                            if(!optics||!same_optics(*optics,frame.optics)){
                                optics=frame.optics;projection.reset();content={};
                                lastPairAt=0;ResetEvent(gate);
                                for(auto& slot:gpu->slots)if(slot.stage==Slot::Ready)slot.stage=Slot::Free;
                            }
                        }
                        collect();
                        const bool scene=selected&&frame.tracking&&tracked.valid()&&projection&&content.active()&&!routing.hold;
                        if(!frame.tracking)++missingPose;
                        if(scene&&canCopy)for(auto& slot:gpu->slots){
                            if(slot.stage==Slot::Ready&&slot.generation==selected&&slot.appliedProfile==projection->token&&
                               slot.head.valid()&&slot.head.origin==tracked.origin&&
                               slot.viewEpochs[0]&&slot.viewEpochs[0]==slot.viewEpochs[1]&&
                               slot.rendererEpoch>=slot.viewEpochs[0]&&slot.rendererEpoch-slot.viewEpochs[0]<=1&&
                               routing.allows(slot.serial)&&
                               (!chosen||slot.serial>chosen->serial))chosen=&slot;
                        }
                        for(auto& slot:gpu->slots)
                            if((canCopy||!scene) && &slot!=chosen&&slot.stage==Slot::Ready)slot.stage=Slot::Free;
                        if(chosen){
                            chosen->stage=Slot::Sending;
                            requested=Layer::projection;
                        }else if(scene&&lastPairAt&&now-lastPairAt<=300&&pairRevision==ticket&&
                                 projectionToken==projection->token&&routing.allows(acceptedSerial)){
                            requested=Layer::projection;
                        }else lastPairAt=0;
                    }
                    if(requested!=Layer::projection){
                        wantMenu=true;ResetEvent(gate);
                        // Menu copies and the session blitter share q. No
                        // CPU fence round trip is needed for this handoff.
                        if(canCopy)screen=menu.take_on(q.Get(),routing.boundary);
                        if(screen.image||(lastMenuAt&&now-lastMenuAt<=500&&
                           routing.allows_menu(menuSerial,menuRevision,ticket)))requested=Layer::theatre;
                    }else{
                        if(chosen&&xrHud.load())screen=menu.take_on(q.Get(),routing.boundary);
                        else if(wantMenu)menu.reset();
                        wantMenu=false;
                        lastMenuAt=0;
                    }
                }
                const auto before=trace?timing::now_ns():0;
                bool copied=false;
                uint64_t transferred{};
                const bool split=chosen&&gpu->splitQueues();
                if(chosen){
                    oxr::ProducerPoint producer{};
                    if(split)producer={gpu->fence.Get(),chosen->fence};
                    copied=xr.eyes(chosen->images->output(0),chosen->images->output(1),chosen->bounds,producer,chosen->head,screen.image.Get());
                    if(split&&copied){
                        // Block reuse of this slot until OpenXR has sampled it.
                        // The producer can continue rendering into other slots.
                        transferred=gpu->xrReadValue+1;
                        check(q->Signal(gpu->xrReadComplete.Get(),transferred),"OpenXR consumed stereo");
                        gpu->xrReadValue=transferred;
                    }
                    if(!copied)requested=Layer::none;
                }else if(screen.image){
                    if(xr.screen(screen.image.Get(),screen.window,screen.scaling)){
                        menuSerial=screen.serial;menuRevision=ticket;lastMenuAt=now;
                    }else requested=Layer::none;
                }
                {
                    std::lock_guard g(lock);
                    if(stopping||ticket!=revision)requested=Layer::none;
                    if(requested==Layer::theatre&&!routing.allows_menu(menuSerial,menuRevision,revision))requested=Layer::none;
                    if(requested==Layer::projection&&(!projection||failed||
                        !routing.allows(chosen?chosen->serial:acceptedSerial)||
                        (chosen?chosen->appliedProfile:projectionToken)!=projection->token))requested=Layer::none;
                }
                const auto shown=xr.end(requested);
                const auto after=trace?timing::now_ns():0;
                {
                    std::lock_guard g(lock);
                    if(chosen){
                        chosen->xrReadFence=transferred;
                        if(!split&&copied)chosen->fence=gpu->signal();
                        chosen->stage=Slot::Free;
                    }
                    if(stopping||ticket!=revision)continue;
                    if(shown==Layer::theatre){
                        ++quadFrames;quadSerial=menuSerial;lastPairAt=0;
                    }else if(shown==Layer::projection&&!chosen)++repeatFrames;
                    else if(shown==Layer::projection&&chosen&&copied&&routing.allows(chosen->serial)){
                        ++accepted;acceptedGeneration=chosen->generation;acceptedUpdate=chosen->update;
                        lastRenderedHead=chosen->head;
                        if(screen.image)++xrHudFrames;
                        acceptedSerial=chosen->serial;lastAcceptedAt=lastPairAt=GetTickCount64();
                        pairRevision=ticket;projectionToken=chosen->appliedProfile;lastMenuAt=0;
                        const auto d=chosen->images->output(0)->GetDesc();sourceWidth=UINT(d.Width);sourceHeight=d.Height;
                        correlate(unpairedAccepts,unpairedSamples,{chosen->generation,chosen->serial});
                        if(trace)trace->push({timing::Kind::accepted,after,chosen->frame,
                            {chosen->drawBegin,chosen->queued,poseBegin,poseEnd,before}});
                        SetEvent(gate);
                    }else {++xrIdle;if(chosen){++skipped;notice(timing::Kind::skipped);}}
                }
            }
        }catch(const std::exception& ex){
            std::lock_guard g(lock);notice(timing::Kind::error);info=ex.what();++lastInitError;
        }
        std::unique_ptr<Gpu> old;
        {
            std::lock_guard g(lock);
            session=false;sessionEpoch=0;optics.reset();projection.reset();content={};wantMenu=true;
            tracked={};lastRenderedHead={};
            ResetEvent(gate);old=std::move(gpu);outstanding=nullptr;
        }
        if(old)try{old->drain();}catch(...){}
        std::unique_lock g(lock);
        if(stopping)return;
        retryMs=500u<<std::min(4u,retries++);
        cv.wait_for(g,std::chrono::milliseconds(retryMs),[&]{return stopping;});
    }
}
