// HUD coordinates are authored for the 512 by 448 PS2 raster.
constexpr float hudX=640.f/512, hudY=480.f/448;
using HudTexture=std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)>;
HudTexture hud_texture(SDL_Renderer* r,const Atlas& a) {
    HudTexture t(SDL_CreateTexture(r,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STATIC,a.width,a.height),SDL_DestroyTexture);
    check(bool(t));
    check(SDL_UpdateTexture(t.get(),nullptr,a.rgba.data(),a.width*4));
    check(SDL_SetTextureBlendMode(t.get(),SDL_BLENDMODE_BLEND));
    return t;
}
template<typename T> T hud_value(const Bytes& bytes,size_t offset) {
    if (offset>bytes.size() || bytes.size()-offset<sizeof(T)) throw std::runtime_error("Invalid HUD table");
    T result;
    std::memcpy(&result,bytes.data()+offset,sizeof(T));
    return result;
}

struct FieldHud {
    SDL_Renderer* r;
    std::vector<HudTexture> radar;
    Bytes overlay;
    float tick{},angle{};
    int level{},frame{};
    FieldHud(SDL_Renderer* renderer,const std::filesystem::path& archive,const std::filesystem::path& mods)
        :r(renderer),overlay(load_asset(archive,mods,2).bytes) {
        auto images=load_asset(archive,mods,0x6497);
        for (int n=0;n<4;++n) radar.push_back(hud_texture(r,read_merged_picture(images.bytes,n)));
    }
    template<class T> T read(size_t addr) const { return hud_value<T>(overlay,addr-0x516a80); }

    // ENCRADAR_Open and func_0055AC80. Scripted contacts do not increment
    // FMAP_EncountRitsu, the random encounter meter.
    void encounter(float dt,float rate) {
        tick+=dt*30;
        while (tick>=1) {
            tick-=1;
            angle=std::fmod(angle+read<float>(0x5a0ec0+level*4),360.f);
            if (++frame>=read<int>(0x5a0ed0+level*4)) {
                frame=0;
                level=(rate>read<float>(0x5a0ee0))+(rate>=read<float>(0x5a0ee4))+(rate>=read<float>(0x5a0ee8));
            }
        }
        constexpr size_t pulses[]={0x5a0a90,0x5a0bd8,0x5a0cf8,0x5a0df0};
        auto pulse=pulses[level]+frame*8;
        for (int i=0;i<4;++i) {
            auto d=read<std::array<int,8>>(0x5a09f8+i*32);
            float scale=i==2?read<float>(pulse):1.f;
            SDL_FPoint pivot{d[4]*scale*hudX,d[5]*scale*hudY};
            SDL_FRect dst{(21+d[0]+d[4])*hudX-pivot.x,(21+d[1]+d[5])*hudY-pivot.y,
                          d[2]*scale*hudX,d[3]*scale*hudY};
            auto t=radar[i].get();
            if (i==2) {
                auto color=read<SDL_Color>(0x5a0a80+level*4);
                check(SDL_SetTextureColorMod(t,color.r,color.g,color.b));
                check(SDL_SetTextureAlphaMod(t,Uint8(std::clamp(read<float>(pulse+4),0.f,255.f))));
            }
            check(SDL_RenderTextureRotated(r,t,nullptr,&dst,i==3?angle:0,&pivot,SDL_FLIP_NONE));
        }
    }

    void draw(const Room& room,const Player& player,float dt) {
        encounter(dt,room.area==4?player.risk:0);
        if(!gamecfg::values[5]) return;
        auto& map=room.minimap;
        SDL_FRect box{fieldWidth-(512-327)*hudX,295*hudY,161*hudX,129*hudY};
        check(SDL_SetRenderDrawColor(r,2,47,57,135));
        check(SDL_RenderFillRect(r,&box));
        SDL_Rect clip{int(std::ceil(box.x)),int(std::ceil(box.y)),int(box.w),int(box.h)};
        check(SDL_SetRenderClipRect(r,&clip));
        auto plot=[&](const std::vector<Triangle>& model,Point origin,float scale,float yaw,float alpha) {
            std::vector<SDL_Vertex> verts;
            verts.reserve(model.size()*3);
            float c=std::cos(yaw),s=std::sin(yaw),cr=std::cos(map.rotation),sr=std::sin(map.rotation);
            for (auto& tri:model) for (auto* v:{&tri.a,&tri.b,&tri.c}) {
                float x=origin.x-player.pos.x+scale*(v->p.x*c+v->p.z*s);
                float z=origin.z-player.pos.z+scale*(v->p.z*c-v->p.x*s);
                float px=box.x+box.w*(.5f+(x*cr+z*sr)/(200*2.28426f));
                float py=box.y+box.h*(.5f+(z*cr-x*sr)/(200*1.95569f));
                verts.push_back({{px,py},{v->r/255.f,v->g/255.f,v->b/255.f,alpha*v->alpha/255.f},{}});
            }
            check(SDL_RenderGeometry(r,nullptr,verts.data(),int(verts.size()),nullptr,0));
        };
        plot(map.floor,{},1,0,room.area==4?64/255.f:80/255.f);
        if(room.area!=4) plot(map.entrance,map.entry,1.5f,0,.88f);
        plot(map.arrow,player.pos,room.area==4?2.f:1.5f,player.facing+3.14159265f,1);
        check(SDL_SetRenderClipRect(r,nullptr));
    }
};
