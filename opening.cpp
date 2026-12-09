#include "preferences.h"
#include "opening.h"
#include "menu_layout.h"
#include "smoke_capture.h"
#include "assets.h"
#include <SDL3/SDL.h>
extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
}
#include <algorithm>
#include <format>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace {
void avcheck(int result) {
    if (result >= 0) return;
    char msg[AV_ERROR_MAX_STRING_SIZE]{};
    av_strerror(result,msg,sizeof(msg));
    throw std::runtime_error(std::string("Opening movie: ") + msg);
}
void check(bool ok) { if (!ok) throw std::runtime_error(SDL_GetError()); }
struct Movie {
    AVFormatContext* file = nullptr;
    AVCodecContext* video = nullptr;
    AVCodecContext* audio = nullptr;
    AVFrame* frame = av_frame_alloc();
    AVPacket* packet = av_packet_alloc();
    SDL_Texture* texture = nullptr;
    SDL_AudioStream* sound = nullptr;
    ~Movie() {
        SDL_DestroyAudioStream(sound);
        SDL_DestroyTexture(texture);
        av_frame_free(&frame);
        av_packet_free(&packet);
        avcodec_free_context(&video);
        avcodec_free_context(&audio);
        avformat_close_input(&file);
    }
    int open_stream(AVMediaType type, AVCodecContext*& decoder) {
        const AVCodec* codec = nullptr;
        int id = av_find_best_stream(file,type,-1,-1,&codec,0);
        avcheck(id);
        decoder = avcodec_alloc_context3(codec);
        if (!decoder) throw std::bad_alloc();
        avcheck(avcodec_parameters_to_context(decoder,file->streams[id]->codecpar));
        avcheck(avcodec_open2(decoder,codec,nullptr));
        return id;
    }
};
std::string path_utf8(const std::filesystem::path& path) {
    auto bytes = std::filesystem::absolute(path).generic_u8string();
    return {bytes.begin(),bytes.end()};
}
}

static std::shared_ptr<SDL_AudioStream> decode_adx(const std::filesystem::path& archive,
    const std::filesystem::path& mods, int index, bool smoke, std::vector<int16_t>* pcm) {
    Movie m;
    if (!m.frame || !m.packet) throw std::bad_alloc();
    auto entry=archive_entry(archive,index);
    auto replacement=prefs::asset(mods,index);
    // US ADX v4 uses two 18-byte channel blocks per 32 stereo frames.
    // Keep the 0x8001 end marker (one channel block), excluding AFS padding.
    if(!std::filesystem::exists(replacement)) {
        unsigned char h[16]{};
        std::ifstream source(archive,std::ios::binary);
        source.seekg(entry.offset).read(reinterpret_cast<char*>(h),sizeof h);
        if(source && h[5]==18 && h[7]==2) {
            uint64_t samples=(uint64_t(h[12])<<24)|(h[13]<<16)|(h[14]<<8)|h[15];
            uint64_t length=(h[2]<<8)+h[3]+4+36*((samples+31)/32);
            if(length+18<=entry.size) {
                unsigned char marker[2]{};
                source.seekg(uint64_t(entry.offset)+length).read(reinterpret_cast<char*>(marker),2);
                if(source && marker[0]==0x80 && marker[1]==1) entry.size=uint32_t(length+18);
            }
        }
    }
    auto url=std::filesystem::exists(replacement) ? "file:"+path_utf8(replacement) :
        std::format("subfile,,start,{},end,{},,:file:{}",entry.offset,
                    uint64_t(entry.offset)+entry.size,path_utf8(archive));
    avcheck(avformat_open_input(&m.file,url.c_str(),av_find_input_format("adx"),nullptr));
    avcheck(avformat_find_stream_info(m.file,nullptr));
    m.open_stream(AVMEDIA_TYPE_AUDIO,m.audio);
    SDL_AudioSpec spec{SDL_AUDIO_S16,2,m.audio->sample_rate};
    if (pcm && spec.freq!=48000) throw std::runtime_error("Expected 48 kHz music");
    if (!smoke && (SDL_WasInit(SDL_INIT_AUDIO) || SDL_InitSubSystem(SDL_INIT_AUDIO)))
        m.sound=SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&spec,nullptr,nullptr);
    if (!smoke && !m.sound) SDL_Log("Scene audio unavailable: %s",SDL_GetError());
    std::vector<int16_t> samples;
    int total=0;
    for (;;) {
        int rc=av_read_frame(m.file,m.packet);
        if (rc==AVERROR_EOF) break;
        avcheck(rc);
        avcheck(avcodec_send_packet(m.audio,m.packet));
        av_packet_unref(m.packet);
        while ((rc=avcodec_receive_frame(m.audio,m.frame))>=0) {
            auto* f=m.frame;
            if (f->format!=AV_SAMPLE_FMT_S16P || f->ch_layout.nb_channels!=2)
                throw std::runtime_error("Invalid scene ADX format");
            samples.resize(2*f->nb_samples);
            for (int c=0;c<2;++c)
                for (int j=0;j<f->nb_samples;++j)
                    samples[2*j+c]=reinterpret_cast<int16_t*>(f->data[c])[j];
            if (pcm) pcm->insert(pcm->end(),samples.begin(),samples.end());
            if (m.sound) check(SDL_PutAudioStreamData(m.sound,samples.data(),int(samples.size()*2)));
            total+=f->nb_samples;
        }
        if (rc!=AVERROR(EAGAIN) && rc!=AVERROR_EOF) avcheck(rc);
    }
    if (!total) throw std::runtime_error("Empty scene ADX");
    if (!pcm) std::cout<<"Scene ADX "<<index<<" samples "<<total<<std::endl;
    auto* stream=m.sound;
    m.sound=nullptr;
    return {stream,SDL_DestroyAudioStream};
}

std::shared_ptr<SDL_AudioStream> scene_audio(const std::filesystem::path& archive,
    const std::filesystem::path& mods, int index, bool smoke) {
    return decode_adx(archive,mods,index,smoke,nullptr);
}

std::vector<int16_t> music_pcm(const std::filesystem::path& archive,
    const std::filesystem::path& mods, int index) {
    std::vector<int16_t> pcm;
    decode_adx(archive,mods,index,true,&pcm);
    return pcm;
}

bool play_opening(SDL_Renderer* r, const std::filesystem::path& archive,
                  const std::filesystem::path& mods, bool smoke, SDL_Texture* plate) {
    Movie m;
    if (!m.packet || !m.frame) throw std::bad_alloc();
    auto replacement = prefs::asset(mods,25753);
    std::string url;
    if (std::filesystem::exists(replacement)) url = "file:" + path_utf8(replacement);
    else {
        auto entry = archive_entry(archive,0x6499);
        url = std::format("subfile,,start,{},end,{},,:file:{}",entry.offset,
                          uint64_t(entry.offset)+entry.size,path_utf8(archive));
    }
    avcheck(avformat_open_input(&m.file,url.c_str(),av_find_input_format("mpeg"),nullptr));
    avcheck(avformat_find_stream_info(m.file,nullptr));
    int vid = m.open_stream(AVMEDIA_TYPE_VIDEO,m.video);
    int aud = m.open_stream(AVMEDIA_TYPE_AUDIO,m.audio);
    m.texture = SDL_CreateTexture(r,SDL_PIXELFORMAT_IYUV,SDL_TEXTUREACCESS_STREAMING,m.video->width,m.video->height);
    check(m.texture != nullptr);
    SDL_AudioSpec spec{SDL_AUDIO_S16, m.audio->ch_layout.nb_channels, m.audio->sample_rate};
    if (spec.channels != 2) throw std::runtime_error("Expected stereo opening audio");
    if (!smoke && (SDL_WasInit(SDL_INIT_AUDIO) || SDL_InitSubSystem(SDL_INIT_AUDIO))) {
        m.sound = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&spec,nullptr,nullptr);
    }
    if (!smoke && !m.sound) SDL_Log("Opening audio unavailable: %s",SDL_GetError());
    std::vector<int16_t> samples;
    uint64_t start = 0;
    int video_frames = 0;
    int64_t audio_samples = 0;
    bool quit = false, skip = false;
    auto events = [&] {
        SDL_Event e;
        while (prefs::poll(&e)) {
            if (e.type == SDL_EVENT_QUIT) quit = true;
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat &&
                (e.key.key == SDLK_ESCAPE || e.key.key == SDLK_RETURN)) skip = true;
        }
    };
    auto decode = [&](AVCodecContext* codec, AVPacket* packet) {
        avcheck(avcodec_send_packet(codec,packet));
        for (;;) {
            int result = avcodec_receive_frame(codec,m.frame);
            if (result == AVERROR(EAGAIN) || result == AVERROR_EOF) break;
            avcheck(result);
            auto* f = m.frame;
            if (codec == m.audio) {
                if (f->format != AV_SAMPLE_FMT_S16P || f->ch_layout.nb_channels != 2)
                    throw std::runtime_error("Unexpected ADX sample format");
                samples.resize(size_t(f->nb_samples)*2);
                auto* l = reinterpret_cast<const int16_t*>(f->data[0]);
                auto* right = reinterpret_cast<const int16_t*>(f->data[1]);
                for (int i=0; i<f->nb_samples; ++i) { samples[i*2]=l[i]; samples[i*2+1]=right[i]; }
                if (m.sound) check(SDL_PutAudioStreamData(m.sound,samples.data(),int(samples.size()*2)));
                audio_samples += f->nb_samples;
            } else {
                if (f->format != AV_PIX_FMT_YUV420P || f->width != m.video->width || f->height != m.video->height)
                    throw std::runtime_error("Unexpected opening video format");
                if (!video_frames) {
                    start = SDL_GetTicksNS();
                    if (m.sound) check(SDL_ResumeAudioStreamDevice(m.sound));
                }
                auto rate = m.file->streams[vid]->r_frame_rate;
                if (rate.num <= 0 || rate.den <= 0) throw std::runtime_error("Invalid opening frame rate");
                uint64_t due = start + av_rescale(video_frames,1000000000LL * rate.den,rate.num);
                while (!smoke && !quit && !skip && SDL_GetTicksNS() < due) {
                    events();
                    SDL_Delay(1);
                }
                if (quit || skip) return;
                check(SDL_UpdateYUVTexture(m.texture,nullptr,f->data[0],f->linesize[0],
                      f->data[1],f->linesize[1],f->data[2],f->linesize[2]));
                SDL_FRect screen{menu::inset,0,640,480};
                check(SDL_SetRenderDrawColor(r,0,0,0,255));
                check(SDL_RenderClear(r));
                // Keep the film untouched. Subdue the menu artwork during playback.
                check(SDL_SetTextureColorMod(plate, 95, 105, 115));
                check(SDL_SetTextureAlphaMod(plate, 255));
                for (bool right : {false, true}) {
                    SDL_FRect src{right ? menu::margin + 512.f : menu::margin - menu::extra,
                                  0, menu::extra, 448};
                    SDL_FRect dst{right ? screen.x + screen.w : 0, 0, menu::inset, 480};
                    check(SDL_RenderTexture(r, plate, &src, &dst));
                    SDL_FRect trim{right ? dst.x : dst.w - 1, 0, 1, 480};
                    check(SDL_SetRenderDrawColor(r, 87, 116, 135, 255));
                    check(SDL_RenderFillRect(r, &trim));
                }
                check(SDL_SetTextureColorMod(plate, 255, 255, 255));
                check(SDL_RenderTexture(r,m.texture,nullptr,&screen));
                if (smoke && video_frames == 600) capture_presentation(r, "movie.bmp");
                if (smoke && video_frames == 1750) capture_presentation(r, "opening.bmp");
                check(SDL_RenderPresent(r));
                ++video_frames;
            }
        }
    };
    while (!quit && !skip) {
        events();
        int result = av_read_frame(m.file,m.packet);
        if (result == AVERROR_EOF) {
            decode(m.video,nullptr);
            decode(m.audio,nullptr);
            if (m.sound) {
                check(SDL_FlushAudioStream(m.sound));
                while (!quit && !skip && SDL_GetAudioStreamQueued(m.sound) > 0) { events(); SDL_Delay(5); }
            }
            break;
        }
        avcheck(result);
        if (m.packet->stream_index == vid) decode(m.video,m.packet);
        else if (m.packet->stream_index == aud) decode(m.audio,m.packet);
        av_packet_unref(m.packet);
    }
    if (!skip && !quit && (!video_frames || !audio_samples)) throw std::runtime_error("Empty opening sequence");
    std::cout << "Opening playback: " << video_frames << " frames, " << audio_samples << " stereo samples\n";
    return !quit;
}
