// SLUS_212.70, SWEF phase table 0x285B80. Phase 2 is func_00101BF0.
// Keep the two walkers independent of the combat RNG.
struct BattleSwitch {
    using s8=int8_t;
    using s32=int32_t;
    using f32=float;
    struct MazeSetupInfo { uint8_t width,height,preset,mode; } info{};
    struct MazeWallGrid { s8 cells[7][9]; };
    struct Preset { MazeWallGrid horiz,vert; s8 points[8]; } preset{};
    s8 D_003C9B40[7][9]{},D_003C9B80[7][9]{},D_003C9BC0[6][8]{},D_003CA6F8[48]{};
    MazeWallGrid D_003C9C08{},D_003C9C48{};
    int D_003C9BF0{},D_003C9BF4{},D_003C9BF8{},D_003C9BFC{},D_003C9C00{},D_003C9C04{};
    int D_003C9C88{},D_003C9C8C{},D_003C9C90{},D_003C9C94{},D_003C9C98{},D_003C9C9C{};
    int D_003C9CA0{},D_003C9CA1{},D_003C9CA2{},D_003C9CA3{},D_003C9CA4{};
    int D_00285870{},D_00285888{};
    float D_003C9CA8[3][220]{};
    uint32_t seed{};
    uint32_t RND_Godo0() { return seed=seed*0x10dcdu+1; }
    std::array<int,48> start{};
    SDL_Color tint{};
    int end=0;
#include "switch_path.inl"

    void prepare(const std::filesystem::path& archive,unsigned type,uint32_t random) {
        if(type>5) throw std::runtime_error("Unknown SWEF switch");
        std::ifstream game(archive.parent_path()/"SLUS_212.70",std::ios::binary);
        auto read=[&](unsigned va,auto& value) {
            if(va<0xff000 || !game.seekg(va-0xff000).read(reinterpret_cast<char*>(&value),sizeof(value)))
                throw std::runtime_error("Cannot read SWEF table");
        };
        read(0x285b68+type*4,info);
        if(info.width!=(type==5?6:8) || info.height!=6 || info.preset>2 || info.mode>4)
            throw std::runtime_error("Invalid SWEF layout");
        if(info.preset) {
            uint32_t addresses[3];
            read(0x285858+(info.preset-1)*12,addresses);
            read(addresses[0],preset.horiz);
            read(addresses[1],preset.vert);
            read(addresses[2],preset.points);
        }
        read(info.mode==2?0x3b3440:0x3b3438,tint);
        seed=random;
        func_00102688(&info);
        func_00102D78(&info);
        D_00285888=0;
        end=D_003C9CA4;
        for(int frame=1;frame<=D_003C9CA4;++frame) {
            int first=D_00285888;
            func_001035E8();
            for(int k=first;k<D_00285888;++k) {
                int i=D_003CA6F8[k];
                start.at(i)=frame;
                int ticks=info.mode==0?6:info.mode==4?18:16;
                if(info.mode==3) {
                    ticks=1;
                    while((i/info.width+1)*D_003C9CA3+ticks-.75f*ticks*ticks>=0) ++ticks;
                }
                end=std::max(end,frame+ticks);
            }
        }
        if(D_00285888!=D_003C9CA4) throw std::runtime_error("Incomplete SWEF path");
    }
    // func_00104060 and func_00104560, in the original 512 x 448 coordinates.
    void play(SDL_Renderer* r,SDL_Texture* image,bool fast) const {
        float sx=fieldWidth/512,sy=480.f/448;
        auto clock=SDL_GetTicksNS();
        for(int t=0;t<=end;++t) {
            if(fast && t!=D_003C9CA4/2 && t!=end) continue;
            SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(r,0,0,0,255);
            SDL_RenderClear(r);
            SDL_RenderTexture(r,image,nullptr,&menu::canvas);
            for(int i=0;i<D_003C9CA4;++i) {
                int age=t-start[i];
                float x=float(i%info.width*D_003C9CA2),y=float(i/info.width*D_003C9CA3);
                float w=float(std::min(D_003C9CA2,512-int(x))),h=float(std::min(D_003C9CA3,448-int(y)));
                SDL_FRect box{x*sx,y*sy,w*sx,h*sy};
                if(info.mode==0) {
                    int base=std::max(188,255-16*std::min(t+1,start[i]+1));
                    SDL_SetRenderDrawColor(r,0,0,0,Uint8(std::max(0,base-32*std::max(0,age+1))));
                } else if(age<0) continue;
                else if(info.mode<3) {
                    auto fade=[&](int v){return Uint8(v*std::clamp(11-age,0,8)/8);};
                    int alpha=age<4?std::min(127,(age+1)*32):std::min(255,127+32*std::max(0,age-10));
                    SDL_SetRenderDrawColor(r,fade(tint.r),fade(tint.g),fade(tint.b),Uint8(alpha));
                } else SDL_SetRenderDrawColor(r,0,0,0,info.mode==3?Uint8(std::min(255,(age+1)*16)):255);
                SDL_RenderFillRect(r,&box);
            }
            if(info.mode>=3) for(int i=0;i<D_003C9CA4;++i) {
                int age=t-start[i];
                if(age<0) continue;
                float x=float(i%8*64),y=float(i/8*75);
                SDL_FRect src{x*image->w/512,y*image->h/448,image->w/8.f,std::min(75.f,448-y)*image->h/448};
                SDL_FRect dst{x*sx,y*sy,64*sx,std::min(75.f,448-y)*sy};
                if(info.mode==3) dst.y+=((age+1)-.75f*(age+1)*(age+1))*sy;
                else {
                    if(age>=16) continue;
                    float factor=std::cos(age*(3.141592f/32));
                    dst.x+=(1-factor)*dst.w/2; dst.w*=factor;
                    SDL_SetTextureAlphaMod(image,Uint8(255*factor));
                }
                SDL_RenderTexture(r,image,&src,&dst);
            }
            SDL_SetTextureAlphaMod(image,255);
            SDL_SetRenderDrawColor(r,255,255,255,info.mode?255:127);
            for(int k=0;k<2;++k) for(int j=0;j<3 && t>j && t-j<=D_003C9CA4;++j) {
                int p=(t-j-1)*4+2*k;
                SDL_SetRenderDrawColor(r,255,255,255,Uint8((255-85*j)/(info.mode?1:2)));
                SDL_RenderLine(r,D_003C9CA8[0][p]*sx,D_003C9CA8[1][p]*sy,
                               D_003C9CA8[0][p+1]*sx,D_003C9CA8[1][p+1]*sy);
            }
            if(!fast) {
                SDL_RenderPresent(r);
                Uint64 now=SDL_GetTicksNS(),deadline=clock+(t+1)*16666667ull;
                if(now<deadline) SDL_DelayNS(deadline-now);
            }
        }
    }
};
