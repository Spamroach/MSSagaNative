#pragma once
#include "checkpoint.h"
#include "menu_layout.h"
#include "name_entry.h"
#include "sound.h"
#include <algorithm>
#include <array>
#include <memory>
#include <stdexcept>

// BMAP SL_StartGameDataLoad/Save, func_00549200 and func_0054A918.
// Two virtual cards use native checkpoint records, independent of PS2 memory cards.
struct SaveMenu {
    enum Step { Closed, Cards, Files, Confirm } step=Closed;
    enum Result { Waiting, Cancel, Done };
    int card=0,index=0,top=0;
    bool saving=false,yes=false;
    std::string error;
    std::array<std::string,16> names;
    std::array<bool,16> occupied{};
    std::optional<Checkpoint> data;
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> bg{nullptr,SDL_DestroyTexture};

    void open(SDL_Renderer* r,const std::filesystem::path& archive,const std::filesystem::path& mods,
              std::optional<Checkpoint> snapshot={}) {
        if(!bg) {
            auto a=menu::extend(read_merged_picture(load_asset(archive,mods,0x6489).bytes,0),false);
            bg.reset(SDL_CreateTexture(r,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STATIC,a.width,a.height));
            if(!bg || !SDL_UpdateTexture(bg.get(),nullptr,a.rgba.data(),int(a.width)*4))
                throw std::runtime_error(SDL_GetError());
            SDL_SetTextureBlendMode(bg.get(),SDL_BLENDMODE_BLEND);
        }
        step=Cards;
        saving=snapshot.has_value();
        data=std::move(snapshot);
        card=0;
        error.clear();
    }
    void scan(const SaveSlot& storage) {
        index=0;
        auto newest=std::filesystem::file_time_type::min();
        for(int i=0;i<16;++i) {
            auto file=storage.entry(card,i);
            std::error_code ec;
            occupied[i]=std::filesystem::exists(file.path(),ec) || bool(ec);
            names[i]=saving?"New data":"Unused file";
            if(!occupied[i]) continue;
            std::string status;
            auto c=file.read(status);
            names[i]=c?c->pilot+"    "+status:"Corrupt data";
            auto stamp=std::filesystem::last_write_time(file.path(),ec);
            if(c && !ec && stamp>newest) { newest=stamp; index=i; }
        }
        top=std::clamp(index-2,0,11);
        step=Files;
    }
    Result input(const SaveSlot& storage,unsigned pad) {
        if(!pad || step==Closed) return Waiting;
        error.clear();
        if(pad&0xa0) {
            sound::play(0xfe);
            if(step==Cards) { step=Closed; return Cancel; }
            step=step==Confirm?Files:Cards;
        } else if(pad&0xf000) {
            if(step==Confirm) yes=!yes;
            else if(step==Cards) card^=1;
            else {
                index=(index+((pad&0x9000)?15:1))%16;
                top=std::clamp(top,index-4,index);
            }
            sound::play(0xfc);
        } else if(pad&0x40) {
            if(step==Cards) scan(storage);
            else if(step==Files && !saving && !occupied[index]) { sound::play(0xff); return Waiting; }
            else if(step==Files && occupied[index]) { yes=!saving; step=Confirm; }
            else if(step==Confirm && !yes) step=Files;
            else {
                auto file=storage.entry(card,index);
                if(!saving) data=file.read(error);
                if(saving?file.write(*data):data.has_value()) {
                    step=Closed;
                    return Done;
                }
                error=saving?"Unable to save the game.":"Unable to load this file.";
                sound::play(0xff);
                step=Files;
                return Waiting;
            }
            sound::play(0xfd);
        }
        return Waiting;
    }
    // BMAP func_00548B70 / func_00548C80, full-screen black prim 0x71C.
    void fade(SDL_Renderer* r,SDL_Texture* font,bool entering) const {
        Uint64 start=SDL_GetTicksNS();
        for(int i=0;i<=6;++i) {
            draw(r,font);
            int alpha=std::min(255,i*50);
            SDL_SetRenderDrawColor(r,0,0,0,Uint8(entering?255-alpha:alpha));
            SDL_RenderFillRect(r,nullptr);
            SDL_RenderPresent(r);
            Uint64 now=SDL_GetTicksNS(),target=start+(i+1)*16666667ull;
            if(target>now) SDL_DelayNS(target-now);
        }
    }
    void draw(SDL_Renderer* r,SDL_Texture* font) const {
        SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_BLEND);
        for(int i=0;i<480;++i) {
            SDL_SetRenderDrawColor(r,190-69*i/479,183-77*i/479,177-85*i/479,255);
            SDL_RenderLine(r,0,float(i),menu::width,float(i));
        }
        SDL_RenderTexture(r,bg.get(),&menu::backgroundSource,&menu::canvas);
        auto row=[&](float y,bool highlight,const std::string& text) {
            SDL_FRect b{menu::inset+48,y,544,49};
            SDL_SetRenderDrawColor(r,highlight?37:16,highlight?96:38,highlight?129:56,235);
            SDL_RenderFillRect(r,&b);
            SDL_SetRenderDrawColor(r,highlight?255:129,highlight?218:169,highlight?119:188,255);
            SDL_RenderRect(r,&b);
            draw_font_g22(r,font,{b.x+20,y+11,11,24},text);
        };
        auto label=[](int n){ return "MEMORY CARD slot "+std::to_string(n+1); };
        row(31,false,std::string(saving?"Save Game":"Load Game")+(step==Cards?"":"       "+label(card)));
        if(step==Cards) {
            for(int i=0;i<2;++i) row(177.f+i*60,card==i,label(i));
        } else {
            for(int i=top;i<top+5;++i)
                row(99.f+59*(i-top),index==i,(i<9?"0":"")+std::to_string(i+1)+"    "+names[i]);
            if(step==Confirm) row(405,true,std::string(saving?"Overwrite this file?":"Load this file?")+
                                       (yes?"      [Yes]    No":"       Yes    [No]"));
            else if(!error.empty()) row(405,false,error);
        }
    }
};
