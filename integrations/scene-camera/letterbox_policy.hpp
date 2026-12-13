// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

namespace flvr::letterbox {
using Grid = std::array<std::array<std::uint8_t,64>,12>;
// Square sampling cells on a 16:9 primary image.
inline constexpr unsigned apertureColumns=64, apertureRows=36;
using ApertureGrid=std::array<std::array<std::uint8_t,apertureColumns>,apertureRows>;
enum class Picture { unknown, wide, full, roundView, choices };

inline bool round_view(const ApertureGrid& frame) {
    constexpr unsigned cells=apertureColumns*apertureRows;
    constexpr unsigned minimum=26;
    constexpr unsigned maximum=cells*12/100;
    std::array<bool,cells> pending{};
    unsigned pixels{};
    for(unsigned y=0;y<apertureRows;++y){
        for(unsigned x=0;x<apertureColumns;++x){
            if(frame[y][x]<=4)continue;
            if(++pixels>maximum)return false;
            pending[y*apertureColumns+x]=true;
        }
    }
    if(pixels<minimum)return false;

    // Require one compact round window on a black field. Ignore a small
    // amount of disconnected text, but reject a split screen or thin stripe.
    for(unsigned start=0;start<cells;++start){
        if(!pending[start])continue;
        std::array<unsigned,maximum> queue{};
        queue[0]=start;
        pending[start]=false;
        unsigned count=1,x0=apertureColumns,y0=apertureRows,x1=0,y1=0,peak=0;
        for(unsigned i=0;i<count;++i){
            const auto x=queue[i]%apertureColumns,y=queue[i]/apertureColumns;
            x0=std::min(x,x0);x1=std::max(x,x1);
            y0=std::min(y,y0);y1=std::max(y,y1);
            peak=std::max(peak,unsigned(frame[y][x]));
            for(unsigned yy=y?y-1:0;yy<=std::min(y+1,apertureRows-1);++yy){
                for(unsigned xx=x?x-1:0;xx<=std::min(x+1,apertureColumns-1);++xx){
                    const auto cell=yy*apertureColumns+xx;
                    if(!pending[cell])continue;
                    pending[cell]=false;
                    queue[count++]=cell;
                }
            }
        }
        if(count<minimum||count*100<pixels*85||peak<23)continue;
        const auto w=x1-x0+1,h=y1-y0+1;
        const auto area=w*h;
        if(x0<1||y0<1||x1>=apertureColumns-1||y1>=apertureRows-1||
           w>20||h>20||w*100<68*h||w*100>145*h||
           count*100<52*area||count*100>90*area)continue;
        // A round vignette has empty corners in its own bounds.
        const unsigned corners=(frame[y0][x0]<=4)+(frame[y0][x1]<=4)+
                               (frame[y1][x0]<=4)+(frame[y1][x1]<=4);
        if(corners>=3)return true;
    }
    return false;
}

inline bool supported(unsigned width,unsigned height) {
    return width>=640 && width<=8192 && height>=360 && height<=4608 &&
           width*9==height*16;
}

// Existing aperture rows 26 and 27 cross the two staggered keyboard
// answers at y=795 and 825 on a 1080p primary. Inspect the upper key's
// split white face and the lower key's antialiased rim, ignoring the
// countdown ring, localized text, channel order and swapchain alpha.
inline bool choice_keycaps(const std::uint8_t* upper,const std::uint8_t* lower,
                           unsigned width,unsigned height) {
    if(!upper||!lower||!supported(width,height))return false;
    auto pixel=[width](const std::uint8_t* line,unsigned x) {
        return line+4*(x*width/1920);
    };
    auto white=[&](const std::uint8_t* line,unsigned x,int threshold) {
        const auto p=pixel(line,x);
        const auto [low,high]=std::minmax({p[0],p[1],p[2]});
        return low>=threshold && high-low<=36;
    };
    auto dark=[&](const std::uint8_t* line,unsigned x) {
        const auto p=pixel(line,x);
        return std::max({p[0],p[1],p[2]})<145;
    };
    for(unsigned x:{914u,917u,919u,928u,931u,933u})
        if(!white(upper,x,205))return false;
    if(!(dark(upper,923)||dark(upper,924))||!dark(upper,907)||!dark(upper,940))return false;
    for(unsigned x:{952u,956u,960u,964u,967u})
        if(!white(lower,x,155))return false;
    return dark(lower,944)&&dark(lower,976);
}

// Aperture rows 24 and 25 intersect the large white lettering and
// the space below it (y=735 and 765 at 1080p). Count short neutral
// strokes across four bands, allowing horizontal title animation.
// The channel order is irrelevant. No additional GPU readback.
inline bool chapter_title(const std::uint8_t* line,const std::uint8_t* below,
                          unsigned width,unsigned height) {
    if(!line||!below||!supported(width,height))return false;
    auto white=[](const std::uint8_t* row,unsigned x) {
        const auto* p=row+4*x;
        const auto [lo,hi]=std::minmax({p[0],p[1],p[2]});
        return lo>=170 && hi-lo<=42;
    };
    const unsigned left=width*540/1920,right=width*1380/1920;
    unsigned ink{},other{},start{},strokes{},thick{},bands{};
    for(unsigned x=left;x<=right;++x) {
        if(x<right) {
            other+=white(below,x);
            if(white(line,x)) {
                if(!start)start=x;
                ++ink;
                continue;
            }
        }
        if(!start)continue;
        const auto length=(x-start)*1920;
        if(length<=24*width) {
            ++strokes;
            thick+=length>=6*width;
            bands|=1u<<((start-left)*4/(right-left));
        }
        start=0;
    }
    return bands==15 && strokes>=10 && strokes<=34 && thick>=6 &&
           ink*1920>=64*width && ink*1920<=260*width && other*2<ink;
}

// The Retail 16:9 SDR briefings have black bars about 12% high. Require
// both boundaries and lit content spread across the rows inside each edge.
// A fade, a black loading screen or just dark corners offer no evidence.
inline Picture classify(const Grid& samples) {
    unsigned solidBars{},litBars{};
    bool hasEdge[2]{},hasInterior[2]{},hasFlanks[2]{};
    for(unsigned y=0;y<samples.size();++y) {
        unsigned above4{},above12{},above16{},left{},right{};
        for(unsigned x=0;x<64;++x) {
            const auto code=samples[y][x];
            above4+=code>4;
            above12+=code>12;
            above16+=code>16;
            if(code>8) {
                left+=x<20;
                right+=x>=44;
            }
        }
        const unsigned side=y>=6;
        const unsigned row=side?11-y:y;
        if(row<4) {
            solidBars+=above4<=4 && !above12;
            litBars+=above16>=16 && left>=2 && right>=2;
        } else {
            if(row==4)hasEdge[side]=above12>=8;
            else hasInterior[side]=above16>=12;
            hasFlanks[side]|=left>=2 && right>=2;
        }
    }
    if(solidBars==8 && hasEdge[0] && hasEdge[1] && hasInterior[0] &&
       hasInterior[1] && hasFlanks[0] && hasFlanks[1])return Picture::wide;
    if(litBars>=3)return Picture::full;
    return Picture::unknown;
}

// Once the shot is established, verify the same opaque margins and both
// boundaries even if the actors leave one side of the foreground in shadow.
inline bool confirmsMargins(const Grid& samples,const ApertureGrid& aperture) {
    auto dark=[](const auto& row) {
        return std::none_of(row.begin(),row.end(),[](std::uint8_t code){return code>4;});
    };
    auto lit=[](const auto& row) {
        return std::count_if(row.begin(),row.end(),[](std::uint8_t code){return code>12;})>=12;
    };
    for(unsigned i=0;i<4;++i) {
        if(!dark(samples[i])||!dark(samples[samples.size()-1-i]))return false;
    }
    return dark(aperture[3]) && dark(aperture[apertureRows-4]) &&
           lit(aperture[4]) && lit(aperture[apertureRows-5]);
}

// Two cases missed by the ordinary test: dim edges in the funeral, and
// the small spinning save indicator on an otherwise opaque lower bar.
// Require agreement across both sampling grids. Never mask the corner
// when measuring normal gameplay, response keycaps or the round view.
inline bool cinematicEdges(const Grid& samples,const ApertureGrid& aperture) {
    const auto opaque=[](const auto& row,bool indicator=false,unsigned limit=1){
        for(unsigned x=0;x<row.size();++x){
            if(row[x]>limit && !(indicator&&(x==61||x==62)))return false;
        }
        return true;
    };
    const auto mark=[](const auto& row){return std::max(row[61],row[62])>=64;};
    const bool saving=mark(samples[10])&&(mark(aperture[32])||
                      (mark(samples[9])&&mark(aperture[34])));
    for(unsigned i=0;i<4;++i) {
        // The inner 11.5% sample may have a faint fringe from scaled
        // video. All other rows must still be essentially black.
        const unsigned limit=i==3?8:1;
        if(!opaque(samples[i],false,limit)||!opaque(aperture[i])||
           !opaque(samples[11-i],saving&&i!=0,limit)||!opaque(aperture[35-i],saving&&i!=0))return false;
    }
    const auto boundary=[saving](const auto& row) {
        unsigned lit{},bright{},left{},right{};
        for(unsigned x=0;x<row.size();++x) {
            if(row[x]>1){++lit;left+=x<20;right+=x>=44;}
            bright+=row[x]>12;
        }
        return left&&right&&lit>=24&&(!saving||bright>=32);
    };
    if(!boundary(samples[4])||!boundary(samples[5])||
       !boundary(samples[6])||!boundary(samples[7])||
       !boundary(aperture[4])||!boundary(aperture[31]))return false;
    unsigned interior{};
    for(unsigned i=10;i<26;++i){
        const auto& row=aperture[i];
        interior+=std::count_if(row.begin(),row.end(),[](auto code){return code>12;})>=4;
    }
    return interior>=6;
}

inline bool hasWideAperture(const Grid& samples,const ApertureGrid& aperture) {
    if(!confirmsMargins(samples,aperture))return cinematicEdges(samples,aperture);
    auto spansFrame=[](const auto& row) {
        const auto lit=[](std::uint8_t code){return code>12;};
        return std::count_if(row.begin(),row.end(),lit)>=32 &&
               std::count_if(row.begin(),row.begin()+20,lit)>=2 &&
               std::count_if(row.end()-20,row.end(),lit)>=2;
    };
    return spansFrame(aperture[4]) || spansFrame(aperture[apertureRows-5]) ||
           cinematicEdges(samples,aperture);
}

// The opening scope leads into a letterboxed film, a long blackout and
// dim underwater footage. A live 3D camera can see the sky behind all
// three. This guard can extend an existing hold only in that sequence.
class OpeningFade {
    bool scope{},film{};
    std::uint64_t start{};
public:
    bool holding(std::uint64_t now) const {
        return start && now>=start && now-start<90000;
    }
    void observe(Picture& vote,const ApertureGrid* frame,std::uint64_t captured,
                 bool showing,bool confirmedWide) {
        if(!frame || (start&&!holding(captured))) {*this={};return;}
        if(vote==Picture::roundView)scope=true;
        if(!scope)return;
        if(confirmedWide)film=true;
        if(!film || !showing)return;
        if(!start && vote!=Picture::unknown)return;
        unsigned visible{},bright{};
        for(const auto& row:*frame)for(auto code:row) {
            visible+=code>4;
            bright+=code>64;
        }
        // Allow a few lit cells for the objective in the upper left.
        if(!start && visible<=12)start=captured;
        if(holding(captured)&&vote==Picture::full&&bright<apertureColumns*apertureRows/16)
            vote=Picture::unknown;
    }
};

// Chapter 16's dossier pans over a dark map. The lower edge remains
// present but only a few cells are bright. Use it to continue a film,
// never to start one. Require a strong opposite edge and a lit interior.
inline bool dossierMargins(const Grid& samples,const ApertureGrid& aperture) {
    const auto dark=[](const auto& row,unsigned threshold) {
        return std::all_of(row.begin(),row.end(),[=](auto x){return x<=threshold;});
    };
    for(unsigned i=0;i<4;++i) {
        const unsigned limit=i==3?8:1;
        if(!dark(samples[i],limit)||!dark(samples[11-i],limit)||
           !dark(aperture[i],1)||!dark(aperture[35-i],1))return false;
    }
    const auto band=[](const auto& row,unsigned minBright){
        return std::count_if(row.begin(),row.end(),[](auto x){return x>1;})>=28 &&
               std::count_if(row.begin(),row.end(),[](auto x){return x>12;})>=minBright;
    };
    if(!band(samples[4],32)||!band(samples[5],32)||!band(aperture[4],32)||
       !band(samples[6],4)||!band(samples[7],4)||!band(aperture[31],4))return false;
    unsigned lit{};
    for(unsigned i=10;i<26;++i)
        lit+=std::count_if(aperture[i].begin(),aperture[i].end(),[](auto x){return x>12;})>=4;
    return lit>=6;
}

enum class Intro { ice, malta, office, titled };

// The CTF introduction can have faint texture across both black bars.
// Require the step from dark margins to bright content at both edges,
// independently in the border rows and in the full image grid.
inline bool trainingMargins(const Grid& border,const ApertureGrid& image) {
    const auto dark=[](const auto& row) {
        return std::none_of(row.begin(),row.end(),[](auto v){return v>16;}) &&
               std::count_if(row.begin(),row.end(),[](auto v){return v>8;})<=8;
    };
    for(unsigned i=0;i<4;++i)
        if(!dark(border[i])||!dark(border[11-i])||
           !dark(image[i])||!dark(image[35-i]))return false;
    const auto bright=[](auto v){return v>24;};
    const auto spans=[&](const auto& row) {
        return std::count_if(row.begin(),row.end(),bright)>=48 &&
               std::count_if(row.begin(),row.begin()+16,bright)>=8 &&
               std::count_if(row.end()-16,row.end(),bright)>=8;
    };
    if(!spans(border[4])||!spans(border[5])||!spans(border[6])||!spans(border[7])||
       !spans(image[4])||!spans(image[31]))return false;
    return std::count_if(image.begin()+10,image.begin()+26,[&](const auto& row){
        return std::count_if(row.begin(),row.end(),bright)>=16;
    })>=6;
}

// Only the Present thread updates the detector. Completed reads can arrive
// late or out of order. A new stereo session starts without any old votes.
class Detector {
    // Extend only an existing startup hold. Office dialogue can briefly
    // look full-frame across an optics change. Eight extra 150 ms polls
    // allow the letterbox detector to confirm the returning borders.
    static constexpr unsigned officeIntroMs=3000, trainingIntroMs=7000;
    unsigned protectedMs{};
    // A title can fade in after the borders disappear. Extend only
    // an established opening film, never a live stereo picture.
    bool spentTitle{};
    std::uint64_t filmAt{},filmThrough{},lastTitle{};
    bool longFilm() const {return showing&&filmAt&&filmThrough>=filmAt+4000;}
    void endFilm() {
        if(longFilm())spentTitle=true;
        showing=false;
        filmAt=filmThrough=lastTitle=0;
        opening={};
    }
    std::uint64_t session{},serial{},last{},since{},lastWide{},first{};
    std::uint64_t startupAt{},opticalProfile{},lastIntroGrid{};
    unsigned width{},height{},votes{},startupBlacks{};
    Picture candidate{Picture::unknown};
    bool showing{},waitingForFull{},filmStart{};
    OpeningFade opening;
public:
    void advance(std::uint64_t generation,std::uint64_t now,bool guardStartup=false,std::uint64_t profile=0) {
        if(generation!=session) {
            *this={};
            session=generation;
            waitingForFull=guardStartup;
            startupAt=now;
            opticalProfile=profile;
        } else if(last && (now<last || now-last>650)) {
            votes=0;
            candidate=Picture::unknown;
            // A completed same-source title read may be waiting in poll().
            // Resolve this one stale interval after draining the queue.
            if(now<last||!longFilm())endFilm();
        }
        const auto holdLimit=lastTitle?8500u:6000u;
        if(showing && (now<lastWide || now-lastWide>holdLimit) && !opening.holding(now))
            endFilm();
        // A new scene can start drawing the street behind an opaque
        // black transition. Only extend on fresh, full-grid evidence.
        // Keep the previous bound for missing samples or a partial grid.
        // A delayed readback can arrive in this very Present. The intro
        // timeout for missing samples runs after polling, never before it.
        const auto limit=startupBlacks>=2?12000u:(protectedMs?protectedMs:1800u);
        if(waitingForFull && (now<startupAt || now-startupAt>=limit ||
           (!protectedMs && now-startupAt>=1800 && !recent_primary(now))))waitingForFull=false;
    }
    // Allow a short readback gap only after this detector has received
    // a valid full grid. This does not make an old sample a new frame.
    bool finishIntroSample(std::uint64_t now) {
        if(longFilm() && last && (now<last||now-last>650))endFilm();
        if(!waitingForFull||!protectedMs||now<startupAt||now-startupAt<1800)return false;
        if(lastIntroGrid && lastIntroGrid<=now && now-lastIntroGrid<1800)return false;
        waitingForFull=false;
        return true;
    }
    // Never rearm a spent startup hold. Missing samples and verified
    // black transitions keep their original deadlines.
    bool expectFilm(Intro intro=Intro::ice) {
        if(!waitingForFull||filmStart)return false;
        filmStart=true;
        if(intro==Intro::malta)protectedMs=trainingIntroMs;
        else if(intro==Intro::office)protectedMs=officeIntroMs;
        else if(intro==Intro::titled)protectedMs=3500;
        return true;
    }
    void observe(std::uint64_t generation,std::uint64_t frame,std::uint64_t captured,
                 std::uint64_t now,unsigned w,unsigned h,const Grid& samples,
                 const ApertureGrid* aperture=nullptr,bool choices=false,bool title=false,
                 bool titledCheckpoint=false) {
        if(!generation || generation!=session || frame<=serial || !captured ||
           captured>now || now-captured>350 || captured<=last || !supported(w,h))return;
        serial=frame;
        if(!first)first=captured;
        if(w!=width || h!=height || (last && captured-last>400)) {
            width=w;height=h;votes=0;candidate=Picture::unknown;
            opening={};
            startupBlacks=0;
        }
        last=captured;
        if(protectedMs&&waitingForFull&&aperture&&captured>=startupAt)lastIntroGrid=captured;
        auto vote=aperture&&choices?Picture::choices:classify(samples);
        if(vote==Picture::unknown&&aperture) {
            if(round_view(*aperture))vote=Picture::roundView;
            else if(hasWideAperture(samples,*aperture))vote=Picture::wide;
            else if(protectedMs==trainingIntroMs && captured>=startupAt &&
                    captured-startupAt<trainingIntroMs && trainingMargins(samples,*aperture))
                vote=Picture::wide;
        }
        opening.observe(vote,aperture,captured,showing,
                        vote==Picture::wide&&candidate==Picture::wide&&captured-since>=110);
        if(waitingForFull) {
            if(!aperture || showing)startupBlacks=0;
            else if(startupBlacks<2) {
                unsigned visible{};
                for(const auto& row:*aperture)
                    visible+=std::count_if(row.begin(),row.end(),[](auto value){return value>4;});
                startupBlacks=vote==Picture::unknown && visible<=12 ? startupBlacks+1 : 0;
            }
        }
        if(vote==Picture::unknown) {
            if(showing&&aperture&&(confirmsMargins(samples,*aperture)||dossierMargins(samples,*aperture)))
                lastWide=captured;
            votes=0;
            candidate=vote;
            return;
        }
        if(vote!=Picture::full)lastWide=captured;
        if(candidate!=vote) {
            votes=0;since=captured;candidate=vote;
        }
        if(votes<9)++votes;
        // A montage or an office camera cut can contain apparently full
        // frames. Do not let them cancel the bounded opening interval.
        const bool inIntro=protectedMs&&captured>=startupAt&&captured-startupAt<protectedMs;
        if(!inIntro&&vote==Picture::full && votes>=3 && captured-since>=(filmStart?1500u:300u))
            waitingForFull=false;
        if(vote==Picture::roundView ||
           ((vote==Picture::wide||vote==Picture::choices)&&votes>=2&&captured-since>=110))showing=true;
        if(showing)startupBlacks=0;
        if(vote==Picture::roundView||vote==Picture::choices)
            filmAt=filmThrough=lastTitle=0;
        if(showing&&vote==Picture::wide&&aperture&&!spentTitle) {
            if(!filmAt&&titledCheckpoint)filmAt=captured;
            if(filmAt)filmThrough=captured;
        }
        if(longFilm()&&aperture&&vote==Picture::full&&title)lastTitle=captured;
        // The opaque 3D view can remain fully animated behind a video.
        // Brief fades or a bright flash near the border must not reveal it.
        if(vote==Picture::full && votes>=6 && captured-since>=1000) {
            // At 150 ms polling, leave time for the title to appear.
            // Once seen, three clear polls normally conclude the hold.
            // advance() also expires a stale read or a stuck title.
            if(longFilm()&&aperture&&
               (lastTitle?captured-lastTitle<450:captured-since<3900))return;
            endFilm();
        }
    }
    bool title_consumed() const {return spentTitle;}
    bool title_visible() const {return lastTitle!=0;}
    bool active() const {return showing;}
    // Never certify a pre-cut sample for a later frame. Unknown, dark and
    // pending theatre votes must go through the normal content gate.
    std::uint64_t full_frame(std::uint64_t now) const {
        return !showing&&!waitingForFull&&candidate==Picture::full&&recent_primary(now)?serial:0;
    }
    bool recent_primary(std::uint64_t now) const {return last&&last<=now&&now-last<=350;}
    bool round_view_active() const {return showing&&candidate==Picture::roundView;}
    bool choices_active() const {return showing&&candidate==Picture::choices&&votes>=2&&last-since>=110;}
    // Arm only after identifying an SDR primary. A successful full-screen
    // run or timeout consumes this hold for the entire source generation.
    bool awaitingFull() const {return waitingForFull;}
    bool changedOptics(std::uint64_t profile) const {return profile && profile!=opticalProfile;}
    // At startup the theatre already owns the display. Keep it during
    // confirmation of the first wide sample, before any live pair is shown.
    bool startingWide(std::uint64_t now) const {
        return !showing && first && now>=first && now-first<=350 &&
               candidate==Picture::wide && since==first;
    }
};

// A camera can change optics while the same checkpoint is playable.
// A confirmed release spends the checkpoint guard for this live session,
// independent of how many primary detector tokens are created later.
class CheckpointOpening {
    std::uint64_t settled{},finishedTitle{};
public:
    // A brief startup projection must not consume a later title.
    bool canWatchTitle(std::uint64_t live) const {return live&&live!=finishedTitle;}
    void observeTitle(const Detector& detector,std::uint64_t live) {
        if(live&&detector.title_consumed())finishedTitle=live;
    }
    bool arm(Detector& detector,std::uint64_t live,Intro intro) const {
        return live && live!=settled && detector.expectFilm(intro);
    }
    void observeRelease(const Detector& detector,std::uint64_t live,std::uint64_t now) {
        if(live&&detector.full_frame(now))settled=live;
    }
};

// Stream state is protected by the existing submission lock. A scene or
// theatre transition cannot re-enable a queued eye pair from before it.
struct Routing {
    std::uint64_t boundary{};
    bool hold{};
    bool change(std::uint64_t selected,std::uint64_t generation,
                std::uint64_t present,bool next) {
        if(!generation || selected!=generation || !present || present<=boundary || hold==next)return false;
        hold=next;
        boundary=present;
        return true;
    }
    bool allows(std::uint64_t frame) const {return !hold && (!boundary || frame>boundary);}
    // The original picture is copied after routing this Present. It may
    // bridge a release while the first new pair is still rendering.
    bool allows_menu(std::uint64_t frame,std::uint64_t copiedRevision,std::uint64_t currentRevision) const {
        return frame && frame>=boundary && copiedRevision==currentRevision;
    }
};
} // namespace flvr::letterbox
