#include "sound.h"
#include "game_config.h"
#include "assets.h"
#include "opening.h"
#include "preferences.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <fstream>
#include <iostream>
#include <map>
#include <mutex>
#include <stdexcept>

namespace sound {
using Path=std::filesystem::path;
constexpr int rate=48000;
static void require(bool ok) { if(!ok) throw std::runtime_error("Invalid game audio data"); }
static Bytes raw(const Path& archive,const Path& mods,unsigned index,size_t limit=4000000) {
    auto path=prefs::asset(mods,index);
    size_t pos=0,n;
    if(std::filesystem::exists(path)) n=std::filesystem::file_size(path);
    else {
        path=archive;
        auto entry=archive_entry(path,index);
        pos=entry.offset; n=entry.size;
    }
    Bytes data(std::min(n,limit));
    std::ifstream in(path,std::ios::binary);
    require(bool(in.seekg(pos).read(reinterpret_cast<char*>(data.data()),data.size())));
    return data;
}
static unsigned le16(const Bytes& b,size_t p) { return b.at(p)|(b.at(p+1)<<8); }
static unsigned le32(const Bytes& b,size_t p) { return le16(b,p)|(le16(b,p+2)<<16); }

struct Clip {
    std::vector<float> pcm;
    double step=1;
    size_t loop=0;
};
using Bank=std::array<Clip,66>;
static void effects(Bank& bank,const Bytes& h,const Bytes& body) {
    // sehd1 program 0 -> split -> sample set -> sample -> VAG in sebd1.
    auto record=[&](int header,unsigned id)->size_t {
        size_t table=le32(h,header);
        require(id<=le32(h,table+12));
        return table+le32(h,table+16+4*id);
    };
    size_t program=record(0x24,0);
    require(h.at(program+4)==bank.size() && h.at(program+5)==20);
    for(size_t i=0;i<bank.size();++i) {
        size_t split=program+le32(h,program)+20*i;
        size_t set=record(0x28,le16(h,split));
        size_t sample=record(0x2c,le16(h,set+4));
        unsigned id=le16(h,sample);
        size_t vag=record(0x30,id);
        size_t start=le32(h,vag),end=id==65?body.size():le32(h,record(0x30,id+1));
        require(start<end && end<=body.size() && (end-start)%16==0);
        auto& clip=bank[i];
        clip.step=double(le16(h,vag+4))/rate;
        require(clip.step>0);
        int a=0,b=0;
        constexpr int filter[][2]={{0,0},{60,0},{115,-52},{98,-55},{122,-60}};
        for(size_t p=start;p<end;p+=16) {
            int f=body[p]>>4,shift=body[p]&15,flags=body[p+1];
            require(f<5 && shift<=12);
            if(flags&4) clip.loop=clip.pcm.size();
            for(int j=0;j<28;++j) {
                int n=(body[p+2+j/2]>>((j&1)*4))&15;
                if(n>=8) n-=16;
                int v=((n*4096)>>shift)+((a*filter[f][0]+b*filter[f][1]+32)>>6);
                b=a; a=std::clamp(v,-32768,32767);
                clip.pcm.push_back(a/32768.f);
            }
            if(flags&1) break;
        }
        require(!clip.pcm.empty());
    }
}

struct Track {
    std::vector<int16_t> pcm;
    size_t begin=0,end=0;
};
struct Voice { const Clip* clip=nullptr; double pos=0; bool repeat=false; };
struct Mixer {
    Path archive,mods;
    Bank bank;
    std::map<int,Track> tracks;
    const Track* song=nullptr;
    bool oneShot=false;
    size_t frame=0,next=0;
    float gain=1,target=1;
    int ramp=0;
    std::array<Voice,16> voices{};
    std::mutex lock;
    bool playedMusic=false,playedEffect=false,failed=false,test=false;
    SDL_AudioStream* output=nullptr;
    ~Mixer() { if(output) SDL_DestroyAudioStream(output); }

    Track load(int id) {
        // US sound_dll table at 0x4970. ADX v4 loop coordinates are stereo frames.
        unsigned index=le16(load_asset(archive,mods,10).bytes,0x4970+2*id);
        auto h=raw(archive,mods,index,56);
        auto be=[&](int p){return (unsigned(h.at(p))<<24)|(h.at(p+1)<<16)|(h.at(p+2)<<8)|h.at(p+3);};
        Track t;
        t.pcm=music_pcm(archive,mods,index);
        t.end=t.pcm.size()/2;
        // Short ADX v4 jingle headers carry the CRI signature in the loop field.
        unsigned dataStart=4+unsigned(h[2])*256+h[3];
        if(dataStart>=58 && h.at(18)==4 && (h.at(34)||h.at(35)) && be(36)) {
            t.begin=be(40); t.end=be(48);
            require(t.begin<t.end && t.end<=t.pcm.size()/2);
        }
        if(test) std::cout<<"Music "<<id<<" AFS "<<index<<" loop "<<t.begin<<" "<<t.end<<std::endl;
        return t;
    }
    void mix(float* out,int count) {
        std::lock_guard guard(lock);
        for(int i=0;i<count;++i) {
            float l=0,r=0,mono=0;
            if(song) {
                if(ramp) { gain+=(target-gain)/ramp; --ramp; }
                l=song->pcm[2*frame]*(.42f/32768)*gain;
                r=song->pcm[2*frame+1]*(.42f/32768)*gain;
                if(++frame==song->end) {
                    frame=song->begin;
                    if(oneShot) song=nullptr;
                }
                if(l!=0 || r!=0) playedMusic=true;
            }
            for(auto& v:voices) if(auto c=v.clip) {
                auto j=size_t(v.pos);
                auto k=std::min(j+1,c->pcm.size()-1);
                mono+=std::lerp(c->pcm[j],c->pcm[k],float(v.pos-j))*(v.repeat?.16f:.48f);
                v.pos+=c->step;
                if(v.pos>=c->pcm.size()) {
                    if(v.repeat) v.pos-=c->pcm.size()-c->loop;
                    else v={};
                }
            }
            if(mono!=0) playedEffect=true;
            if(gamecfg::mono.load(std::memory_order_relaxed)) l=r=(l+r)*.5f;
            *out++=std::clamp(l+mono,-1.f,1.f);
            *out++=std::clamp(r+mono,-1.f,1.f);
        }
    }
    static void SDLCALL feed(void* ctx,SDL_AudioStream* stream,int bytes,int) {
        auto& m=*static_cast<Mixer*>(ctx);
        float buf[1024];
        while(bytes>0) {
            int n=std::min(512,(bytes+7)/8);
            m.mix(buf,n);
            if(!SDL_PutAudioStreamData(stream,buf,n*8)) {
                std::lock_guard guard(m.lock);
                m.failed=true;
                break;
            }
            bytes-=n*8;
        }
    }
};

static Mixer* active=nullptr;
Session::Session(const Path& archive,const Path& mods,bool smoke) {
    if(smoke && !SDL_getenv("MSSAGA_TEST_AUDIO")) return;
    device=std::make_unique<Mixer>();
    auto& m=*device;
    m.archive=archive; m.mods=mods; m.test=smoke;
    try {
        effects(m.bank,raw(archive,mods,17127),raw(archive,mods,17128));
    } catch(const std::exception& e) {
        if(smoke) throw;
        SDL_Log("Effects unavailable: %s",e.what());
        m.bank={};
    }
    SDL_AudioSpec spec{SDL_AUDIO_F32,2,rate};
    if(SDL_WasInit(SDL_INIT_AUDIO) || SDL_InitSubSystem(SDL_INIT_AUDIO))
        m.output=SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&spec,Mixer::feed,&m);
    if(!m.output || !SDL_ResumeAudioStreamDevice(m.output)) {
        if(smoke) throw std::runtime_error(SDL_GetError());
        SDL_Log("Game audio unavailable: %s",SDL_GetError());
        return;
    }
    active=&m;
}
Session::~Session() { active=nullptr; }
void Session::verify() {
    if(!device) return;
    for(int id:{29,30,31,32,33,34,35,36,37,38,39,68}) preload(id);
    std::lock_guard guard(device->lock);
    if(!device->playedMusic || !device->playedEffect || device->failed)
        throw std::runtime_error("Game audio callback failed or silent");
    // Exercise the exact wrap boundary without waiting for two complete songs.
    Mixer probe;
    for(auto& [id,t]:device->tracks) {
        probe.song=&t;
        probe.frame=t.end-1;
        float out[4];
        probe.mix(out,2);
        require(probe.frame==t.begin+1);
        for(int channel=0;channel<2;++channel)
            require(out[2+channel]==t.pcm[t.begin*2+channel]*(.42f/32768));
    }
    // Six 144-byte VAG entries on the US disc are silent placeholders.
    std::vector<int> silent;
    for(size_t i=0;i<device->bank.size();++i) {
        auto& pcm=device->bank[i].pcm;
        if(std::none_of(pcm.begin(),pcm.end(),[](float v){return v!=0;}))
            silent.push_back(int(i)+0xfc);
    }
    if(silent!=std::vector<int>{0x110,0x117,0x11d,0x120,0x121,0x126})
        throw std::runtime_error("Unexpected silent cues in sehd1");
    std::cout<<"Audio mixer: stereo music and effects OK"<<std::endl;
}
void preload(int id) {
    if(!active || active->tracks.contains(id)) return;
    try { active->tracks.emplace(id,active->load(id)); }
    catch(const std::exception& e) {
        if(active->test) throw;
        SDL_Log("Music %d unavailable: %s",id,e.what());
    }
}
int currentMusic() {
    if(!active) return 0;
    std::lock_guard guard(active->lock);
    for(auto& [id,track]:active->tracks) if(&track==active->song) return id;
    return 0;
}
void music(int id,int from,int to,int ticks) {
    if(!active) return;
    auto& m=*active;
    const Track* track=nullptr;
    if(id) {
        preload(id);
        if(m.tracks.contains(id)) track=&m.tracks.at(id);
    }
    std::lock_guard guard(m.lock);
    m.oneShot=id==71 || id==72;
    if(m.song!=track || m.oneShot) { m.song=track; m.frame=0; }
    m.ramp=ticks*(rate/30);
    m.target=to/127.f;
    m.gain=m.ramp?from/127.f:m.target;
}
void play(int id) {
    if(!active || id<0xfc || id>0x13d) return;
    auto& m=*active;
    auto& c=m.bank[id-0xfc];
    if(c.pcm.empty()) return;
    std::lock_guard guard(m.lock);
    m.voices[1+m.next++%(m.voices.size()-1)]={&c};
}
void testCue(int id,bool pause) {
    if(!active) throw std::runtime_error("Audio device unavailable");
    if(pause) {
        if(!SDL_PauseAudioStreamDevice(active->output)) throw std::runtime_error(SDL_GetError());
        return;
    }
    if(id>=0xfc) {
        hover(id==0x10d);
        if(id!=0x10d) play(id);
    } else {
        // Keep the test browser bounded even after paging through the entire library.
        if(!active->tracks.contains(id)) {
            auto track=active->load(id);
            std::lock_guard guard(active->lock);
            active->song=nullptr;
            active->tracks.clear();
            active->tracks.emplace(id,std::move(track));
        }
        music(id);
    }
    if(!SDL_ResumeAudioStreamDevice(active->output)) throw std::runtime_error(SDL_GetError());
}
void hover(bool on) {
    if(!active) return;
    auto& m=*active;
    std::lock_guard guard(m.lock);
    auto& v=m.voices[0];
    auto& c=m.bank[0x10d-0xfc];
    if(!on) v={};
    else if(!v.clip && !c.pcm.empty()) v={&c,0,true};
}
}
