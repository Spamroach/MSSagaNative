// Included inside field so cinematic assets share the checked RenderWare readers.
namespace {
using namespace DirectX;
XMMATRIX transform(View v, size_t at) {
    auto q = XMVectorSet(real(v,at+12),real(v,at+16),real(v,at+20),real(v,at+24));
    return XMMatrixRotationQuaternion(XMQuaternionNormalize(q)) *
           XMMatrixTranslation(real(v,at),real(v,at+4),real(v,at+8));
}
XMMATRIX sample_track(const std::vector<Key>& keys,float t) {
    valid(!keys.empty());
    auto it=std::upper_bound(keys.begin(),keys.end(),t,[](float x,const Key& k){return x<k.time;});
    auto& a=it==keys.begin()?keys.front():*(it-1);
    auto& b=it==keys.end()?keys.back():*it;
    auto quat=[](const Key& k){return XMVectorSet(k.q[0],k.q[1],k.q[2],k.q[3]);};
    float f=b.time>a.time?(t-a.time)/(b.time-a.time):0.f;
    return XMMatrixRotationQuaternion(blend_rotation(quat(a),quat(b),f)) *
        XMMatrixTranslation(std::lerp(a.p.x,b.p.x,f),std::lerp(a.p.y,b.p.y,f),std::lerp(a.p.z,b.p.z,f));
}
XMMATRIX matrix(View data,size_t p,size_t stride) {
    auto row=[&](size_t n){size_t k=p+n*stride;return XMVectorSet(real(data,k),real(data,k+4),real(data,k+8),n==3?1.f:0.f);};
    return XMMATRIX(row(0),row(1),row(2),row(3));
}
View member0(View v) {
    valid(word(v,0)==0x47524d && word(v,8)>0 && word(v,4)==v.size());
    auto p=word(v,12);return slice(v,p,word(v,p+12));
}
struct Actor {
    struct Node { int parent, track; XMMATRIX bind; int id; XMFLOAT3 scale; };
    struct Delta { XMFLOAT4 q{0,0,0,1}; XMFLOAT3 p{}; };
    std::array<Delta,20> face{},from{},to{};
    int faceId{};
    float blend{};
    std::vector<Node> nodes;
    std::vector<XMMATRIX> inverseBind;
    std::vector<int> tracks;
    struct Influence { size_t bindBase; std::array<uint32_t,4> bits; };
    std::vector<Influence> weights;
    XMMATRIX root;
    Clip clip;
    size_t first{};
    void sample(float time,std::vector<XMMATRIX>& pose) const {
        for (size_t j=0;j<nodes.size();++j) {
            auto& n=nodes[j];
            auto local=n.bind;
            if (n.track>=0 && !clip.tracks.empty())
                local=sample_track(clip.tracks.at(n.track),std::min(time,clip.duration));
            if(faceId && n.id>=6 && n.id<26) {
                auto& d=face[n.id-6];
                local=XMMatrixRotationQuaternion(XMLoadFloat4(&d.q))*local;
                local.r[3]+=XMLoadFloat3(&d.p);
            }
            pose[first+j]=n.parent<0?root:local*pose[first+n.parent];
        }
        for (size_t i=0;i<weights.size();++i) {
            XMMATRIX m=XMMatrixIdentity()*0.f;
            for (auto bits:weights[i].bits) {
                if (!(bits&255)) continue;
                unsigned index=(bits&255)/4-1;
                auto local=inverseBind.at(weights[i].bindBase+index)*pose.at(first+tracks.at(index));
                float w=std::bit_cast<float>(bits&~255u);
                valid(std::isfinite(w) && w>=0 && w<=1);
                m+=local*w;
            }
            pose[first+nodes.size()+i]=m;
        }
    }
};
void load_nodes(Cinema& movie,Actor& actor,View model) {
    actor.first=movie.pose.size();
    auto frames=child(model,14), records=child(frames,1);
    auto tags=chunks(frames,3);
    std::map<unsigned,int> mapping;
    for (size_t j=0;j<tags.size();++j) {
        auto p=4+56*j;
        int parent=get<int32_t>(records,p+48),track=-1;
        valid(parent>=-1 && parent<int(j));
        int id=-1;
        XMFLOAT3 scale{1,1,1};
        for(auto extra:chunks(tags[j],0x11f))
            if(extra.size()>=37 && word(extra,4)==9 && !std::memcmp(extra.data()+8,"eyescale",9))
                scale={real(extra,25),real(extra,29),real(extra,33)};
        for (auto h:chunks(tags[j],0x11e)) {
            id=get<int32_t>(h,4);
            for (unsigned k=0;k<word(h,8);++k)
                mapping[word(h,20+12*k)]=int(word(h,24+12*k));
            auto it=mapping.find(word(h,4));
            if (it!=mapping.end()) {
                track=it->second;
                valid(track>=0 && track<512);
                if (actor.tracks.size()<=unsigned(track)) actor.tracks.resize(track+1,-1);
                actor.tracks[track]=int(j);
            }
        }
        actor.nodes.push_back({parent,track,matrix(records,p,12),id,scale});
    }
    movie.pose.resize(actor.first+actor.nodes.size());
}
void load_clump(Cinema& movie,Actor& actor,View textures,View model,bool effect=false,View shared={}) {
    Room& room=movie.room;
    auto ids=load_textures(room,child(textures,22));
    if(!shared.empty()) ids.merge(load_textures(room,child(shared,22)));
    load_nodes(movie,actor,model);
    std::map<std::pair<size_t,std::array<uint32_t,4>>,uint16_t> jointIds;
    auto geometries=chunks(child(model,26),15);
    for (auto atomic:chunks(model,20)) {
        auto item=child(atomic,1),geom=geometries.at(word(item,4));
        auto materials=material_list(room,geom,ids);
        auto ext=child(geom,3);
        if(chunks(ext,0x510).empty()) {
            // e470210m stores prelit, single-UV RenderWare triangles instead of VIF packets.
            auto raw=child(geom,1);
            auto flags=word(raw,0);
            size_t count=word(raw,8),faces=word(raw,4);
            // FE236 and FE243 particle anchors contain only a morph header.
            // Keep their node animation, with no surface triangles to submit.
            if(!flags && !count && !faces && raw.size()==40 && word(raw,12)==1) continue;
            bool prelit=(flags&8)!=0;
            size_t uv=16+(prelit?4*count:0),indices=uv+8*count,positions=indices+8*faces+24;
            valid((flags==0x1004f || flags==0x1000f || flags==0x10007) && word(raw,12)==1 &&
                  positions+12*count==raw.size() && word(raw,positions-8)==1 &&
                  word(item,0)<actor.nodes.size());
            // e540207m has ten additive rings with a separate material alpha.
            auto pass=effect?field_pass(chunks(child(model,14),3).at(word(item,0))):MaterialPass{};
            auto& output=pass.alpha?room.flares.emplace_back(Part{0,{},pass}).triangles:room.triangles;
            auto mats=chunks(child(geom,8),7);
            auto vertex=[&](size_t index,unsigned alpha) {
                size_t j=get<uint16_t>(raw,index);
                valid(j<count);
                size_t p=positions+12*j,c=16+4*j;
                Vertex v{{real(raw,p),real(raw,p+4),real(raw,p+8)},real(raw,uv+8*j),real(raw,uv+8*j+4),
                         uint8_t(prelit?raw[c]:255),uint8_t(prelit?raw[c+1]:255),uint8_t(prelit?raw[c+2]:255)};
                v.alpha=uint8_t(((prelit?raw[c+3]:255)*alpha+127)/255);
                v.joint=uint16_t(1+actor.first+word(item,0));
                return v;
            };
            for(size_t p=indices;p<indices+8*faces;p+=8) {
                auto mat=get<uint16_t>(raw,p+4);
                unsigned alpha=pass.alpha?child(mats.at(mat),1)[7]:255;
                output.push_back({vertex(p+2,alpha),vertex(p,alpha),vertex(p+6,alpha),materials.at(mat)});
            }
            continue;
        }
        auto mesh=child(ext,0x50e),nat=child(ext,0x510);
        auto skin=chunks(ext,0x116);
        // RpSkin belongs to the geometry. Sosei's torso and wings share
        // tracks but each mesh starts in its own local coordinate system.
        size_t bindBase=0;
        if (!skin.empty()) {
            auto s=child(skin.front(),1);
            valid(s.size()>=8 && s[4] && s[4]==actor.tracks.size());
            std::vector<XMMATRIX> bind;
            for (int k=0;k<s[4];++k) bind.push_back(matrix(s,8+s[5]+k*64,16));
            auto& tables=actor.inverseBind;
            while(bindBase<tables.size() &&
                  std::memcmp(tables.data()+bindBase,bind.data(),bind.size()*sizeof(XMMATRIX)))
                bindBase+=bind.size();
            if(bindBase==tables.size()) tables.insert(tables.end(),bind.begin(),bind.end());
        }
        size_t off=16;
        for (unsigned k=0;k<word(mesh,4);++k) {
            auto n=word(nat,off);
            auto block=slice(nat,off+8,n);
            off+=8ull+n;
            auto mat=materials.at(word(mesh,16+8ull*k));
            size_t start=room.triangles.size();
            if (skin.empty()) {
                // GM glass (nodes 33/34) uses Alpha/Blend/zmask. Its CLUT
                // includes alpha below the opaque cutout threshold.
                if(effect || (ids.contains("gm070") && mat==ids.at("gm070"))) {
                    auto node=word(item,0);
                    auto pass=field_pass(chunks(child(model,14),3).at(node));
                    if(pass.alpha) {
                        valid(node<actor.nodes.size());
                        auto& out=room.flares.emplace_back(Part{0,{},pass}).triangles;
                        strips(out,block,mat);
                        for(auto& tri:out) for(auto* v:{&tri.a,&tri.b,&tri.c})
                            v->joint=uint16_t(1+actor.first+node);
                        continue;
                    }
                }
                strips(room.triangles,block,mat);
                unsigned node=word(item,0);
                valid(node<actor.nodes.size());
                for (size_t j=start;j<room.triangles.size();++j) {
                    auto& tri=room.triangles[j];
                    for (auto* v:{&tri.a,&tri.b,&tri.c}) v->joint=uint16_t(1+actor.first+node);
                }
            } else {
                // PS2 skin pipeline. REF tags address weight vectors, then
                // CNT/RET supply the corresponding VIF triangle strips.
                std::vector<uint16_t> joints;
                for (size_t p=0;p<block.size();) {
                    auto tag=word(block,p),kind=tag>>28,count=tag&65535;
                    size_t addr=16ull*word(block,p+4);
                    if (kind==3) {
                        joints.clear();
                        for (unsigned j=0;j<count;++j) {
                            auto w=get<std::array<uint32_t,4>>(block,addr+j*16);
                            auto [it,added]=jointIds.try_emplace(std::make_pair(bindBase,w),uint16_t(1+actor.first+actor.nodes.size()+jointIds.size()));
                            if (added) actor.weights.push_back({bindBase,w});
                            joints.push_back(it->second);
                        }
                        p+=16;
                    } else {
                        valid(kind==1 || kind==6);
                        if (count) {
                            auto packet=slice(block,p,16ull*(1+count));
                            Bytes bytes(packet.begin(),packet.end());
                            bytes[3]=0x60;
                            strips(room.triangles,bytes,mat,joints);
                        }
                        p+=16ull*(1+count);
                        if (kind==6) break;
                    }
                }
            }
            for (size_t j=start;j<room.triangles.size();++j) {
                auto& tri=room.triangles[j];
                for (auto* v:{&tri.a,&tri.b,&tri.c}) v->r=v->g=v->b=235;
            }
        }
    }
    movie.pose.resize(actor.first+actor.nodes.size()+actor.weights.size());
    if(room.area!=0x20000+46 && room.area!=0x20000+49 && room.area!=18855 && room.area!=17793 && room.area!=17823 && room.area!=17893 && room.area!=17917 && room.area!=17945 && movie.pose.size()>1024) throw std::runtime_error("Town pose size "+std::to_string(movie.pose.size()));
}
void load_actor(Cinema& movie,Actor& actor,View mdl) {
    size_t t=132+word(mdl,120),size=word(mdl,124);
    load_clump(movie,actor,slice(mdl,t,size),child(slice(mdl,t+size,word(mdl,128)),16));
}
}
struct Cinema::Data {
    std::vector<Actor> actors;
    XMMATRIX camera;
    Clip path;
    struct Opacity {
        size_t joint;
        std::vector<std::pair<unsigned,float>> keys;
    };
    std::vector<Opacity> fades;
    struct Flare {
        size_t matrix;
        size_t anchor{};
        XMFLOAT3 origin;
        XMFLOAT3 velocity{},offset{};
        int life{},period{},delay{};
        std::vector<std::pair<float,float>> uvKeys;
        std::vector<std::pair<int,bool>> keys;
    };
    std::vector<Flare> flares;
    struct Burst {
        size_t joint, anchor;
        int start, life;
        XMFLOAT3 offset, velocity;
        float from, to, alpha;
    };
    std::vector<Burst> bursts;
    std::vector<size_t> palette;
    size_t scenePoseSize{};
    int motion=-1;
    float elapsed{};
    std::array<XMFLOAT3,3> directions{};
};
Cinema::Cinema(const std::filesystem::path& archive,const std::filesystem::path& mods,int id,int preset,int seatMotion,
               const uint16_t* lead,const uint16_t* gavenger,const Story* story,const std::array<SuitBuild,3>* courtyard,
               int monitorPilot,int monitorBody)
    : data(std::make_shared<Data>()) {
    // Native slots 8..12 are cockpit previews. Keep them separate from SNE IDs.
    // Use the verified DN11 camera height only for its two Sosei actors.
    bool courtyardGeneral=id==1025;
    if(courtyardGeneral) id=40;
    bool transformed=id==1056,boy=id==1037,akter=id==1026,liFang=id==1007,kowloon=id==1042,burly=id==1010,blackPilot=id==1035,alliancePilot=blackPilot || burly || id==1034;
    valid((id>=0 && id<=64) || (id==65 && courtyard) || id==66 || id==67 || id==68 || liFang || kowloon || alliancePilot || akter || boy || transformed);
    bool vargas=id==46;
    bool rescue=(id>=41 && id<=45) || (id>=47 && id<=68);
    bool zock=id==32,system02=id==34,xamel=id==38;
    bool verde=id==27 || id==28;
    bool bedroom=id==26;
    bool marie=bedroom || (id>=13 && id<=15);
    bool ark=id>=22 && id<=25;
    bool orphanage=id>=17 && id<=20;
    if(rescue) id-=16;
    else if(xamel) id=24;
    else if(system02) id=23;
    else if(zock) id=22;
    else if(verde) id-=7;
    else if(bedroom) id=19;
    else if(ark) id-=7;
    else if(orphanage) id-=6;
    else if(marie) id-=5;
    auto load=[&](unsigned i){return load_asset(archive,mods,i).bytes;};
    if (!marie && !orphanage && !ark && !verde && !zock && !system02 && !xamel && !rescue && id>=8) {
        id-=3;
        // me010104m commands 1c, 22, 0d. Camera presets from func_00558DB0.
        bool soldier=id==5,fritz=id==8,aeon=id==26,guardian=id==27,hal=id==28,weaver=id==30,gavenger=id==32,tremmie=id==33,ambusher=id==34,rezner=id==36,sosei=id==37,radio=id==13 || id==18;
        auto table=load(2);
        size_t p=0x7f8f0+32*(preset>=0?preset:soldier?22:16);
        auto q=XMVectorSet(real(table,p+16),real(table,p+20),real(table,p+24),real(table,p+28));
        float height=(soldier || courtyardGeneral || transformed)?0.f:-.02f;
        // Scriptdk return monitors, func_00558DB0 body types 1, 2 and 3.
        if(monitorPilot>=0 && preset==18) {
            if(aeon) height=-.05f;
            if(tremmie) height=-.04f;
        }
        data->camera=XMMatrixRotationQuaternion(q)*XMMatrixTranslation(
            real(table,p),real(table,p+4)+height,real(table,p+8)+.08f);
        room.fov=39.598f;
        nearClip=.2f;
        room.area=0x30000+id+16*(preset+1);
        pose.resize(1);
        for (int n=0;n<2;++n) {
            auto& actor=data->actors.emplace_back();
            actor.root=XMMatrixIdentity();
            if (n) {
                int clipId=seatMotion?seatMotion:soldier?8948:fritz?6024:id==9?5865:id==6?5852:5876;
                auto motion=load((boy || akter || alliancePilot || kowloon || liFang || vargas || radio || aeon || guardian || hal || weaver || gavenger || tremmie || ambusher || rezner || sosei || transformed)?get<uint16_t>(table,0x88224+2*(clipId-10670)):soldier?23797:fritz?20941+clipId-6024:20773+clipId-5852);
                auto m=member0(motion);
                valid((get<uint16_t>(m,22)&32767)==clipId);
                actor.clip=animation(m,true);
                frames=std::max(1,int(std::round(actor.clip.duration*30)));
            }
            if(!n && monitorPilot>=0) {
                // FMAP_getCokpitID, second range (0x45e + pilot). D_0059BFF0
                // maps the monitor variant to a separate, single-layer cockpit.
                valid(monitorPilot<11 && monitorBody>=0);
                size_t row=0x58dd30-0x516a80;
                while(get<int16_t>(table,row)!=-1 && get<int16_t>(table,row)!=monitorBody) row+=4;
                int rank=table.at(0x58dd20-0x516a80+11+monitorPilot);
                int cockpit=10+2*rank+get<int16_t>(table,row+2);
                valid(cockpit>=10 && cockpit<=13);
                auto raw=load(get<uint16_t>(table,0x85570+4*cockpit));
                load_actor(*this,actor,member0(raw));
                continue;
            }
            // Aeon's Zaku II body 7 has cockpit 1 in D_0058DD30 with rank 0.
            if(alliancePilot || transformed) {
                auto raw=load(transformed?(n?19838:19764):n?(blackPilot?19818:burly?19795:19817):burly?19772:19764);
                auto m=member0(raw);
                if(n && !burly && !blackPilot) {
                    // Model 56 still references cm21h02 in Sosei's first dictionary.
                    auto other=load(transformed?19809:19794);
                    auto source=member0(other);
                    size_t size=word(m,124);
                    load_clump(*this,actor,slice(m,132,size),child(slice(m,132+size,word(m,128)),16),
                               false,slice(source,132,word(source,124)));
                } else load_actor(*this,actor,m);
                continue;
            }
            auto raw=load(boy?(n?19820:19764):akter?(n?19810:19764):kowloon?(n?19824:19764):liFang?(n?19792:19768):vargas?(n?19796:19772):sosei?(n?19809:19764):rezner?(n?19793:19764):ambusher?(n?19826:19768):tremmie?(n?19789:19762):gavenger?(n?19790:19768):weaver?(n?19825:19764):hal?(n?19794:19764):guardian?(n?19841:19764):aeon?(n?19787:19764):radio?(id==18?(n?19829:19772):(n?19797:19770)):n?(soldier?19822:fritz?19788:19786):(soldier?19764:fritz?19766:19762));
            load_actor(*this,actor,member0(raw));
        }
        return;
    }
    auto scenePack=load(id==52?17305:id==50?17299:id==51?17301:id==49?17300:id==47?17348:id==46?17342:id>=41?17250+id:id==40?17347:id==39?17289:id==38?17337:id==37?17341:id>=31?17290+id:id>=28?17310+id:rescue?17277+id:xamel?17288:system02?17320:zock?17290:verde?17296+id-20:bedroom?17346:ark?17284+id-15:id==14?17333:orphanage?17334+id-11:marie?17343+id-8:id<4?17311:id==4?17312:id==5?17313:17332);
    valid(word(scenePack,0)==0x47524d);
    size_t off=word(scenePack,12+4*((marie || orphanage || ark || verde || zock || system02 || xamel || rescue)?0:id<4?id:id<6?0:id-6));
    auto s=slice(scenePack,off,word(scenePack,off+4));
    valid(word(s,0)==unsigned(id));
    frames=get<uint16_t>(s,8);
    auto cmd=word(s,72);
    if(id==45) {
        // E1800501 has no primary ADX or secondary sound commands.
        valid(!cmd && !get<uint16_t>(s,26));
        sound=0;
    } else {
    valid(get<uint16_t>(s,cmd)==(id>=46?id+71:id>=41?id+72:id==40?112:id==39?111:id==38?110:id==37?103:73+id+(id>=12 && id<31)) && !get<uint16_t>(s,cmd+2));
    sound=17049+get<uint16_t>(s,cmd)-73;
    }
    auto bmap=load(2);
    for(int j=0;j<get<uint16_t>(s,26);++j) {
        auto cue=get<Sound>(s,cmd+12*j);
        if(j) sounds.push_back(cue); // The primary scene ADX has its own stream.
    }
    for(int j=0;j<get<uint16_t>(s,22);++j) {
        size_t p=word(s,64)+8*j;
        Screen fx{get<uint16_t>(s,p),get<uint16_t>(s,p+2),get<int16_t>(s,p+4)};
        if(fx.id<0) continue;
        // Two SNE_TA2 flash records have a zero end time.
        if(id==12 && fx.id==9 && !fx.end) fx.end=fx.start+1;
        valid(fx.start<=fx.end && fx.end<=frames);
        if(fx.id<=19) {
            auto def=get<std::array<uint8_t,4>>(bmap,0x59adf0-0x516a80+fx.id*4);
            std::copy(def.begin(),def.end(),fx.colors.begin());
        } else if(fx.id>=31 && fx.id<=50) {
            size_t def=0x59aea8-0x516a80+20*(fx.id-31);
            fx.colors=get<std::array<uint8_t,16>>(bmap,def);
            fx.additive=word(bmap,def+16)!=0;
        } else valid(fx.id>=20 && fx.id<=22); // 20/21 framebuffer transitions still pending.
        screens.push_back(fx);
    }
    auto motion=[&](int a) {
        // DM3 stores the camera after the three final actor clips in file order.
        int slot=a==10813?10816:a>=10814 && a<=10816?a-1:a;
        auto bytes=load(get<uint16_t>(bmap,0x88224+2*(slot-10670)));
        auto m=member0(bytes);
        valid(get<uint16_t>(m,22)==a);
        return animation(m,true);
    };
    // The silent flashback retains scene 18's old subtitle table (186..192).
    // Three entries start past frame 630. None belongs to msg_dg0.
    if(id==45) valid(get<uint16_t>(s,18)==7 && get<uint16_t>(s,word(s,56))==186);
    for (int j=0;id!=45 && j<get<uint16_t>(s,18);++j) {
        size_t p=word(s,56)+8*j;
        cues.push_back({get<uint16_t>(s,p),get<uint16_t>(s,p+2),get<uint16_t>(s,p+4)});
    }
    size_t cam=word(s,32);
    data->camera=transform(s,cam);
    nearClip=real(s,cam+28);
    room.fov=real(s,cam+36);
    data->path=motion(get<uint16_t>(s,cam+40));
    // EvtScene_Init creates an ambient and up to two oriented lights.
    int lights=get<uint16_t>(s,12);
    valid(lights>=1 && lights<=4);
    for(int j=0;j<std::min(lights,3);++j) {
        size_t p=word(s,44)+48*j;
        // SNE_TE has a point light on model 497. The field renderer only supports directional lights.
        if(id==46 && j==2) {
            // SNE_TI also uses point lights, including one attached to node 535.
            valid(get<int16_t>(s,p+2)==2 && get<int16_t>(s,p+4)==-1);
            room.lights[j].color={0,0,0};
            continue;
        }
        if(id==49 && j==2) {
            // The third light follows transform 558. Point lights are not yet rendered.
            valid(get<int16_t>(s,p+2)==2 && get<int16_t>(s,p+4)==558);
            room.lights[j].color={0,0,0};
            continue;
        }
        if(id==38 && j==2) {
            valid(get<int16_t>(s,p+2)==2 && get<int16_t>(s,p+4)==497 && real(s,p+40)==20.f);
            room.lights[j].color={0,0,0};
            continue;
        }
        valid(get<int16_t>(s,p+2)==(j?1:0) && get<int16_t>(s,p+4)==-1);
        auto c=get<std::array<uint8_t,3>>(s,p+8);
        room.lights[j].color={c[0]/255.f,c[1]/255.f,c[2]/255.f};
        if(j) {
            auto q=XMVectorSet(real(s,p+24),real(s,p+28),real(s,p+32),real(s,p+36));
            XMStoreFloat3(&data->directions[j],XMVector3Rotate(XMVectorSet(0,0,-1,0),XMQuaternionNormalize(q)));
        }
    }
    room.area=0x20000+id;
    auto pack=load(id==52?19619:id==50?19597:id==51?19611:id==48?19550:id==49?19581:id==47?19542:id==46?19525:id==45?19516:id==44?19510:id==43?19494:id==42?19481:id==41?19471:id==40?19449:id==39?19441:id==38?19432:id==37?19418:id==36?19413:id==35?19406:id==34?19396:id==33?19392:id==32?19385:id==31?19360:id==28?19319:id==29?19332:rescue?(id==25?19246:id==26?19269:19291):xamel?19237:system02?19228:zock?19214:verde?(id==20?19189:19201):bedroom?19184:ark?(id==15?19155:id==16?19163:id==17?19173:19178):id==14?19149:orphanage?(id==11?19110:id==12?19115:19131):marie?(id==8?19087:id==9?19097:19107):id<4?19021:id==4?19047:id==5?19059:19073);
    if(id==34) {
        // FE1120201 references 004 but omits it from its dictionary. Use the same room in FE1120401.
        auto other=load(19413);
        auto source=member0(other);
        world(room,member0(pack),load_textures(room,child(slice(source,132,word(source,124)),22)));
    } else world(room,member0(pack));
    pose.resize(1);
    for (auto& tri:room.triangles) for (auto* v:{&tri.a,&tri.b,&tri.c}) v->joint=1;
    for (int i=0;i<get<uint16_t>(s,10);++i) {
        size_t p=word(s,40)+32*i;
        unsigned model=get<uint16_t>(s,p);
        // SNE_DM effects use consecutive dictionaries, clumps, optional clips and timing.
        static constexpr unsigned effects[]={202,206,210,213,216,219,222,225,228,232,235,239,243,246,249,252,256,260,264,268,272};
        unsigned effect=model>=10055 && model<=10074?effects[model-10055]:0;
        if(model==10056 || model==10071 || model==10072 || model==10073 || model==10074) {
            auto& actor=data->actors.emplace_back();
            actor.root=transform(s,p+4);
            actor.clip=animation(load(effect+2),true);
            auto body=load(effect+1),dict=load(effect);
            load_clump(*this,actor,dict,child(body,16),model==10074);
            continue;
        }
        if((model>=10092 && model<=10096) || model==10077 || (model>=10079 && model<=10081) || model==10084 || model==10086 || (model>=10087 && model<=10090)) {
            auto& actor=data->actors.emplace_back();
            actor.root=transform(s,p+4);
            unsigned file=model>=10092?334+4*(model-10092):model==10090?327:model==10089?323:model==10088?319:model==10087?315:model==10086?311:model==10084?303:model==10077?280:286+3*(model-10079);
            if(model==10081 || model>=10084) actor.clip=animation(load(model>=10092?file:model==10090?327:model>=10088?file+2:model==10081?294:file+3),true);
            auto body=load(model>=10092?file+2:model==10090?329:file+1),dict=load(model>=10092?file+3:model==10090?330:file);
            auto clump=child(body,16);
            load_clump(*this,actor,dict,clump,true);
            // D-file section 1 stores tag, first key and count, then frame/alpha pairs.
            if((model>=10080 && model<10088) || model>=10090) {
                auto timing=load(model>=10092?file+1:model==10090?328:model==10081?295:file+2);
                std::map<int,size_t> rows;
                for(unsigned j=0;j<word(timing,12);++j) {
                    size_t row=word(timing,16)+6ull*j;
                    rows.emplace(get<uint16_t>(timing,row),row);
                }
                for(auto at:chunks(clump,20)) {
                    unsigned node=word(child(at,1),0);
                    int index=int(node);
                    while(index>=0 && !rows.contains(actor.nodes.at(index).id))
                        index=actor.nodes.at(index).parent;
                    if(index<0) continue;
                    size_t row=rows.at(actor.nodes[index].id);
                    auto& fade=data->fades.emplace_back();
                    fade.joint=actor.first+node;
                    size_t start=word(timing,20)+4ull*get<uint16_t>(timing,row+2);
                    for(unsigned j=0;j<get<uint16_t>(timing,row+4);++j) {
                        unsigned frame=get<uint16_t>(timing,start+4*j),alpha=get<uint16_t>(timing,start+4*j+2);
                        valid(alpha<=255 && (fade.keys.empty() || frame>=fade.keys.back().first));
                        fade.keys.emplace_back(frame,alpha/255.f);
                    }
                    valid(!fade.keys.empty());
                }
            }
            continue;
        }
        if(model==10051 || model==10052) {
            // BMAP table 0x8bc16, e470210 mesh, dictionary and HAnim stream.
            auto& actor=data->actors.emplace_back();
            actor.root=transform(s,p+4);
            if(model==10051) actor.clip=animation(load(191),true);
            auto body=load(model==10051?189:194),dict=load(model==10051?190:193);
            load_clump(*this,actor,dict,child(body,16),model==10052);
            continue;
        }
        bool allianceEmitter=model==30553 || model==30554 || model==30557 || model==30514 || model==30518 || model==30525 || model==30532 || model==30537;
        if(model==10097 || effect || allianceEmitter || model==30499 || model==30500 || model==10091 || model==30490 || model==30494 || model==10083 || model==10085 || model==30484 || model==30487 || model==30488 || model==10082 || model==30480 || model==10078 || model==30450 || model==30454 || model==30458 || model==30415 || model==30426 || model==30448 || model==30413 || model==30410 || model==10053 || model==10054 || model==10050 || (model>=30404 && model<=30406) || model==30399 || model==30389 || model==30386 || model==30380 || model==10033 || (model>=10037 && model<=10040) || model==10044 || model==10045 || model==30373 || (model>=30355 && model<=30358) || model==30327 || model==30344 || model==30350 || model==10025 || model==10026 || model==10031 || model==10032 || (model>=10034 && model<=10036)) {
            // RP PrtStd emitters. The texture reference follows the
            // standard emitter block. Each frame indexes one visibility channel.
            Bytes clump,dict,timing;
            if(model>=30000) {
                auto pack=load(allianceEmitter?get<uint16_t>(bmap,0x85306-324*2+2*(model-30000)):model==30499?19443:model==30500?19444:model==30490?19419:model==30494?19423:model==30488?19414:model==30487?19408:model==30484?19399:model==30480?19388:model==30450?19320:model==30454?19333:model==30458?19337:model==30415?19247:model==30426?19270:model==30448?19303:model==30413?19241:model==30410?19232:model>=30404?19218+model-30404:model==30399?19206:model==30389?19186:model==30386?19175:model==30380?19158:model==30373?19134:model>=30355?19099+model-30355:model==30327?19025:model==30344?19066:19083);
                auto m=member0(pack);
                size_t size=word(m,124);
                auto tex=slice(m,132,size),body=slice(m,132+size,word(m,128));
                dict.assign(tex.begin(),tex.end()); clump.assign(body.begin(),body.end());
            } else if(model==10097) {
                dict=load(356); clump=load(355); timing=load(354);
            } else if(model==10091) {
                dict=load(333); clump=load(332); timing=load(331);
            } else if(model==10083) {
                dict=load(302); clump=load(301); timing=load(300);
            } else if(model==10085) {
                dict=load(307); clump=load(308); timing=load(309);
            } else if(model==10082) {
                dict=load(298); clump=load(297); timing=load(296);
            } else if(model==10078) {
                dict=load(285); clump=load(284); timing=load(283);
            } else if(effect) {
                dict=load(effect); clump=load(effect+1); timing=load(effects[model-10054]-1);
            } else if(model==10053 || model==10054) {
                unsigned file=model==10053?197:200;
                clump=load(file); dict=load(file-1); timing=load(file+1);
            } else if(model==10050) {
                clump=load(186); dict=load(185); timing=load(188);
            } else {
                unsigned file=model==10033?132:model==10037?135:model==10038?139:model==10039?143:
                              model==10040?146:model==10044?163:model==10045?167:model==10025?103:model==10026?106:model==10031?117:model==10032?129:model==10034?121:model==10035?124:126;
                clump=load(file); dict=load(file+1); timing=load(file==121 || file==124 || file==163 || file==167?file-1:file==135 || file==139?file+3:file+2);
            }
            auto ids=load_textures(room,child(dict,22));
            auto body=child(clump,16),fr=child(child(body,14),1);
            std::vector<XMMATRIX> parents;
            for(unsigned k=0;k<word(fr,0);++k) {
                auto parent=get<int32_t>(fr,4+56*k+48);
                auto local=matrix(fr,4+56*k,12);
                parents.push_back(local*(parent<0?transform(s,p+4):parents.at(parent)));
            }
            // Scene 22 animates emitter nodes independently of the three main actors.
            size_t anchor=0;
            bool animatedEffect=model==10082 || model==10085 || (effect && effects[model-10054]-effect==4);
            if(zock || (allianceEmitter && get<int16_t>(s,p+2)>=0) || animatedEffect || model==30499 || model==30500 || model==30490 || model==30494 || model==30484 || model==30487 || model==30448 || model==30454 || model==30458) {
                auto& rig=data->actors.emplace_back();
                rig.root=parents.at(0);
                rig.clip=animatedEffect?animation(load(model==10085?310:model==10082?299:effect+2),true):model==10050?animation(load(187),true):motion(get<uint16_t>(s,p+2));
                load_nodes(*this,rig,body);
                anchor=rig.first;
            }
            auto tags=chunks(child(body,14),3);
            for(auto at:chunks(body,20)) {
                unsigned node=word(child(at,1),0);
                auto ext=child(child(at,3),0x130);
                size_t base=148;
                // The embedded RenderWare texture has a variable-length name chunk.
                while(base+188<=ext.size() && !(word(ext,base+148)==6 && word(ext,base+176)==2)) base+=4;
                valid(base+188<=ext.size() && node>=2);
                auto length=word(ext,base+180);
                valid(length && length<=word(ext,base+152));
                auto texture=ids.at(name(slice(ext,base+188,length)));
                Data::Flare fx{pose.size()};
                if(anchor) fx.anchor=anchor+node;
                XMStoreFloat3(&fx.origin,parents.at(node).r[3]);
                if(!timing.empty()) {
                    auto tag=word(child(tags.at(node),0x11e),4);
                    size_t record=word(timing,4);
                    for(unsigned j=0;j<word(timing,0);++j,record+=6)
                        if(get<uint16_t>(timing,record)==tag) break;
                    if(record<word(timing,4)+6*word(timing,0)) {
                        size_t start=word(timing,8)+4*get<uint16_t>(timing,record+2);
                        for(unsigned j=0;j<get<uint16_t>(timing,record+4);++j)
                            fx.keys.emplace_back(get<uint16_t>(timing,start+4*j),get<uint16_t>(timing,start+4*j+2)!=0);
                    }
                }
                // SNE_DM 10033 uses a 32-frame horizontal flame sheet. PrtStd
                // stores normalized lifetime and a pair of UV corners per key.
                float uWidth=1;
                if(model==10033 && name(slice(ext,base+188,length))=="e1002000") {
                    uWidth=real(ext,base+264);
                    valid(uWidth==1.f/32 && word(ext,base+316)==31);
                    for(unsigned j=0;j<31;++j) {
                        size_t key=base+320+40*j;
                        fx.uvKeys.emplace_back(real(ext,key),real(ext,key+8));
                    }
                }
                int life=std::max(1,int(std::round(real(ext,base+64)*30)));
                int spacing=std::max(1,int(std::round(real(ext,base+40)*30)));
                int batch=std::clamp(int(word(ext,base+48)),1,8);
                int count=std::min({int(word(ext,base)),(life+spacing-1)/spacing*batch,32});
                if(rescue) count=std::min(count,id==27?1:2);
                if(orphanage) count=std::min(count,2);
                valid(count>0 && pose.size()+count<1024);
                auto& particles=room.flares.emplace_back();
                particles.pass=field_pass(tags.at(node));
                for(int slot=0;slot<count;++slot) {
                    fx.matrix=pose.size();
                    if(word(ext,base)>1 || !fx.uvKeys.empty()) {
                        fx.life=life;
                        fx.period=std::max(life,(count+batch-1)/batch*spacing);
                        fx.delay=slot/batch*spacing;
                        // Stable samples keep a seek or a skipped render independent of gameplay RNG.
                        uint32_t seed=uint32_t(model*131+node*997+slot*457);
                        auto randSigned=[&]() {seed=seed*1664525u+1013904223u; return (seed>>8)/8388608.f-1;};
                        auto vec=[&](size_t k){return XMVectorSet(real(ext,base+k),real(ext,base+k+4),real(ext,base+k+8),0);};
                        auto jitter=XMVectorSet(randSigned(),randSigned(),randSigned(),0);
                        XMStoreFloat3(&fx.offset,XMVector3TransformNormal(vec(28)*jitter,parents.at(node)));
                        float speed=real(ext,base+56)+randSigned()*real(ext,base+60);
                        XMStoreFloat3(&fx.velocity,XMVector3TransformNormal(vec(72),parents.at(node))*speed);
                    }
                    data->flares.push_back(fx);
                    pose.emplace_back(XMMatrixIdentity());
                    auto corner=[&](float u,float v) {
                        Vertex vertex{{(u-.5f)*real(ext,base+96),(.5f-v)*real(ext,base+100),0},u,v,ext[base+104],ext[base+105],ext[base+106]};
                        vertex.u*=uWidth;
                        vertex.alpha=ext[base+107];
                        vertex.joint=uint16_t(pose.size());
                        return vertex;
                    };
                    auto a=corner(0,0),b=corner(1,0),c=corner(0,1),d=corner(1,1);
                    particles.triangles.push_back({a,b,c,texture});
                    particles.triangles.push_back({b,d,c,texture});
                }
            }
            continue;
        }
        if(model>=40027 && model<=40030) {
            // The two halves of the title and its flash have separate opacity tracks.
            unsigned file=109+2*(model-40027);
            auto bytes=load(file);
            valid(word(bytes,8)==2);
            size_t h=word(bytes,12),k=word(bytes,16);
            Layer layer{int(word(bytes,h+4)),int(word(bytes,h+8)),read_picture(load(file+1),false)};
            valid(layer.bitmap.width==word(bytes,h+12) && layer.bitmap.height==word(bytes,h+16));
            for(;get<int16_t>(bytes,k)>=0;k+=12) {
                auto t=get<int16_t>(bytes,k);
                valid(layer.keys.empty() || t>layer.keys.back().first);
                layer.keys.emplace_back(t,bytes.at(k+9));
            }
            valid(!layer.keys.empty());
            layers.push_back(std::move(layer));
            continue;
        }
        if((id==42 && (model==1025 || model==1029)) || (id==49 && model>=1025 && model<=1027)) {
            // FMAP LDMS maps 0x401..0x40b to unit slots 6..16. Bind the
            // cinematic clips to the shared MS skeleton, including viewer lights.
            int slot=model-0x401;
            auto& actor=data->actors.emplace_back();
            actor.root=transform(s,p+4);
            actor.clip=motion(get<uint16_t>(s,p+2));
            auto rig=load(983);
            load_nodes(*this,actor,child(rig,16));
            valid(actor.tracks.size()==43 && actor.clip.tracks.size()==43);
            const auto* parts=id==49?courtyard->at(slot).parts.data():slot?gavenger:lead;
            loadBuild(room,archive,mods,parts,false,story?&story->paint.at(Story::nameIndex(slot)):nullptr);
            valid(actor.nodes.size()==room.rig.size());
            for(auto& part:room.suit) for(auto& tri:part.triangles) {
                for(auto* v:{&tri.a,&tri.b,&tri.c}) v->joint=uint16_t(1+actor.first+part.bone);
                room.triangles.push_back(tri);
            }
            room.suit.clear();
            room.rig.clear();
            continue;
        }
        if(id==42 && model==21148) {
            // EvtScene_Init places the cockpit and its companion (+0x16) together.
            for(int j=0;j<2;++j) {
                auto raw=load(get<uint16_t>(bmap,0x85574+2*j));
                auto m=member0(raw);
                valid(get<uint16_t>(m,32)==1148+j*22);
                auto& seat=data->actors.emplace_back();
                seat.root=transform(s,p+4);
                if(j) seat.clip=animation(m,true);
                load_actor(*this,seat,m);
            }
            continue;
        }
        if(((id==50 || id==51) && model>=30561 && model<=30568) || (id==52 && model==30569)) model-=30000;
        bool cockpit=model==21107 || model==21108;
        if (model>=10000 && !cockpit) continue;
        int anim=get<int16_t>(s,p+2);
        auto& actor=data->actors.emplace_back();
        actor.root=transform(s,p+4);
        if (anim>=0) actor.clip=motion(anim);
        auto raw=load(get<uint16_t>(bmap,cockpit?0x85570+4*(model-21107):0x85306-324*2+2*model));
        auto m=member0(raw);
        valid(get<uint16_t>(m,32)==(cockpit?1147+model-21107:model));
        if((model==449 || model==497 || model==535 || model==558) && !word(m,124)) {
            // FE840623 is an animated transform without any renderable atomics.
            auto body=child(slice(m,132,word(m,128)),16);
            valid(chunks(body,20).empty());
            load_nodes(*this,actor,body);
        } else if((id==42 || id==46) && model==34) {
            // Character 34 references cm31k01 from character 9's dictionary.
            auto other=load(get<uint16_t>(bmap,0x85306-324*2+2*9));
            auto source=member0(other);
            size_t size=word(m,124);
            load_clump(*this,actor,slice(m,132,size),child(slice(m,132+size,word(m,128)),16),
                       false,slice(source,132,word(source,124)));
        } else if(model==453 || model==538 || (id==49 && model==556)) {
            // FE2090204 rays and both DN11 eye quads use Alpha 1 / Blend 3 / zmask 3.
            auto size=word(m,124);
            load_clump(*this,actor,slice(m,132,size),child(slice(m,132+size,word(m,128)),16),true);
        } else load_actor(*this,actor,m);
        if(id>=1 && id<=3 && (model==1 || model==3)) {
            int channels=0;
            for(auto& n:actor.nodes) if(n.id>=6 && n.id<=25 && n.track>=0) {
                auto& keys=actor.clip.tracks.at(n.track);
                valid(keys.size()>2 && keys.front().time==0 && keys.back().time*30>=frames-1);
                ++channels;
            }
            valid(channels==20 && std::abs(actor.clip.duration*30-frames)<.01f);
            std::cout<<"Face tracks "<<id<<" "<<model<<" "<<channels<<std::endl;
        }
    }
    if(id==46 || (id>=48 && id<=52)) {
        data->scenePoseSize=pose.size();
        packPalette(1);
    }
    std::cout<<"Scene "<<id<<" frames "<<frames<<" cues "<<cues.size()<<" matrices "<<pose.size()<<std::endl;
}
Cinema::Cinema(const std::filesystem::path& archive,const std::filesystem::path& mods,BattleScene scene)
    : data(std::make_shared<Data>()),room(farewell_room(archive,mods,scene.shining?18819:18855)) {
    auto marker=[&](unsigned id) {
        for(auto m:room.markers) if(m.id==id) return m;
        throw std::runtime_error("Missing battle scene marker");
    };
    auto origin=marker(scene.shining?4753:4773);
    auto camera=marker(scene.shining?4754:4789);
    // BMAP func_00530F40: type 6, angle 460 at 100 or 452 at 90.
    auto overlay=load_asset(archive,mods,2);
    auto value=[&](size_t addr){return real(overlay.bytes,addr-0x516a80);};
    size_t preset=0x58de58+32*(6*12+(scene.shining?9:8));
    room.fov=360.f/XM_PI*std::atan(std::tan(value(preset+28)*XM_PI/360.f)/(scene.shining?1.f:.9f));
    nearClip=value(0x58de30+4*8);
    // The low camera sits below the one-sided runway. The normal field pass
    // draws both sides, which would hide the entire suit behind the floor.
    std::erase_if(room.triangles,[&](const Triangle& tri){
        return tri.a.p.y==tri.b.p.y && tri.a.p.y==tri.c.p.y && tri.a.p.y==origin.pos.y;
    });
    // BMAP func_00532750, FMAP_glb_lightfog entry for BT20.
    auto light=slice(overlay.bytes,0x588228-0x516a80+(scene.shining?1:19)*22,22);
    valid(get<uint16_t>(light,0)==(scene.shining?665:683));
    room.lights[0].color={light[6]/255.f,light[7]/255.f,light[8]/255.f};
    room.lights[1].color={light[2]/255.f,light[3]/255.f,light[4]/255.f};
    // func_00531600 replaces the light's initial rotation with FmapMapData::quat.
    auto map=load_asset(archive,mods,room.area);
    valid(word(map.bytes,0)==0x50414d);
    auto q=XMVectorSet(real(map.bytes,100),real(map.bytes,104),real(map.bytes,108),real(map.bytes,112));
    XMStoreFloat3(&data->directions[1],XMVector3Rotate(XMVectorSet(0,0,-1,0),XMQuaternionNormalize(q)));
    for(auto& tri:room.triangles) for(auto v:{&tri.a,&tri.b,&tri.c}) {
        v->joint=1;
        v->r=uint8_t(std::min(255,2*(light[6]+v->r)));
        v->g=uint8_t(std::min(255,2*(light[7]+v->g)));
        v->b=uint8_t(std::min(255,2*(light[8]+v->b)));
    }
    pose.emplace_back(XMMatrixIdentity());
    auto base=XMVectorSet(camera.pos.x,camera.pos.y,camera.pos.z,1);
    auto yaw=XMMatrixRotationY(camera.yaw+value(0x58de10+4*4));
    auto eye=base+XMVector3TransformNormal(XMVectorSet(value(preset),value(preset+4),value(preset+8),0),yaw);
    auto quat=XMVectorSet(value(preset+12),value(preset+16),value(preset+20),value(preset+24));
    auto target=eye+XMVector3TransformNormal(XMVectorSet(0,0,1,0),XMMatrixRotationQuaternion(quat)*yaw);
    data->camera=XMMatrixInverse(nullptr,XMMatrixLookAtLH(eye,target,XMVectorSet(0,1,0,0)));
    if(scene.shining) {
        // Scriptb02 model 1031 maps to LDMS unit 12, template 4.
        auto& actor=data->actors.emplace_back();
        actor.root=XMMatrixRotationY(origin.yaw)*XMMatrixTranslation(origin.pos.x,origin.pos.y,origin.pos.z);
        auto clip=load_asset(archive,mods,scene.salute?25424:20192);
        // The idle clip sets bit 15 in the secondary ID at +22.
        valid(get<uint16_t>(member0(clip.bytes),18)==(scene.salute?10639:5001));
        actor.clip=animation(member0(clip.bytes),true);
        auto rig=load_asset(archive,mods,983);
        load_nodes(*this,actor,child(rig.bytes,16));
        auto parts=get<std::array<uint16_t,10>>(overlay.bytes,0x596da8-0x516a80+4*76+34);
        loadBuild(room,archive,mods,parts.data());
        valid(actor.nodes.size()==room.rig.size() && actor.clip.tracks.size()==43);
        for(auto& part:room.suit) for(auto tri:part.triangles) {
            for(auto* v:{&tri.a,&tri.b,&tri.c}) v->joint=uint16_t(1+actor.first+part.bone);
            room.triangles.push_back(tri);
        }
        room.suit.clear();
        room.rig.clear();
        frames=std::max(1,int(std::round(actor.clip.duration*30)));
        data->scenePoseSize=pose.size();
        packPalette(1);
        return;
    }
    auto& raven=data->actors.emplace_back();
    raven.root=XMMatrixRotationY(origin.yaw)*XMMatrixTranslation(origin.pos.x,origin.pos.y,origin.pos.z);
    // LDMS slot 0, enemy 182, part 336. The live model uses the battle
    // clump and a separate viewer-light joint (D_00286680[68] = 1,0,0).
    constexpr unsigned files[]={
#include "battle_parts.inl"
    };
    auto model=load_asset(archive,mods,files[336]);
    auto textures=load_asset(archive,mods,files[336]+1);
    auto motion=load_asset(archive,mods,25452);
    valid(get<uint16_t>(member0(motion.bytes),22)==10653);
    raven.clip=animation(member0(motion.bytes),true);
    View pack=model.bytes;
    valid(word(pack,0)==0x47524d && word(pack,8)==3);
    auto member=[&](int n) {
        auto p=word(pack,12+4*n);
        auto part=slice(pack,p,(n==2?pack.size():word(pack,16+4*n))-p);
        return slice(part,0,12ull+word(part,4)); // exclude MRG alignment padding
    };
    load_clump(*this,raven,textures.bytes,child(member(0),16),true);
    // BMAP func_00566D98 and func_00566AA8 attach PrtStd emitters to
    // RenderWare hierarchy IDs, not indices in the clump's frame array.
    auto anchor=[&](int id) {
        for(size_t j=0;j<raven.nodes.size();++j)
            if(raven.nodes[j].id==id) return raven.first+j;
        throw std::runtime_error("Raven attachment");
    };
    // LDMS_LightModelDisp mode 2 binds the unlit eye mesh to the animated
    // head. Both the attachment and its child have identity local transforms.
    Actor lamp{};
    size_t first=room.triangles.size();
    load_clump(*this,lamp,member(2),child(member(1),16));
    valid(lamp.nodes.size()==3 && lamp.nodes[2].id==160 && lamp.nodes[2].parent==1 &&
          lamp.nodes[1].id==2 && room.triangles.size()>first);
    auto head=uint16_t(anchor(lamp.nodes[1].id)+1);
    for(auto& tri:std::span(room.triangles).subspan(first)) for(auto v:{&tri.a,&tri.b,&tri.c}) {
        valid(v->joint==lamp.first+3);
        v->joint=head;
        v->normal={};
        v->r=v->g=v->b=255;
    }
    pose.resize(lamp.first);
    frames=ravenBursts.back()+61;
    for(auto [id,start]:{std::pair{1,0},std::pair{12,ravenBursts.back()}}) {
        Screen fx{start,frames,id};
        auto def=get<std::array<uint8_t,4>>(overlay.bytes,0x59adf0-0x516a80+id*4);
        std::copy(def.begin(),def.end(),fx.colors.begin());
        screens.push_back(fx);
    }
    screens.push_back({ravenBursts.front(),ravenBursts.back()+5,22});
    auto emit=[&](int file) {
        auto raw=load_asset(archive,mods,file);
        auto dict=load_asset(archive,mods,file+1);
        auto ids=load_textures(room,child(dict.bytes,22));
        auto body=child(raw.bytes,16);
        auto tags=chunks(child(body,14),3);
        bool arc=file==45;
        uint32_t seed=file;
        auto jitter=[&](){seed=seed*1664525u+1013904223u;return (seed>>8)/8388608.f-1;};
        for(auto at:chunks(body,20)) {
            auto node=word(child(at,1),0);
            auto ext=child(child(at,3),0x130);
            size_t base=148;
            while(base+188<=ext.size() && !(word(ext,base+148)==6 && word(ext,base+176)==2)) base+=4;
            valid(base+188<=ext.size());
            auto length=word(ext,base+180);
            auto key=name(slice(ext,base+188,length));
            auto texture=ids.at(key);
            auto& part=room.flares.emplace_back();
            part.pass=field_pass(tags.at(node));
            auto f=[&](size_t k){return real(ext,base+k);};
            auto color=220+length;
            bool plain=key=="hahen2_a";
            auto size=key=="bom_a07"?356u:color+64;
            float from=plain?f(96):f(size),to=plain?from:f(size+16);
            auto channel=[&](int n){return arc || plain?255:std::clamp(int(std::round(f(color+4*n))),0,255);};
            int count=arc?ravenBursts.front():int(word(ext,base+48));
            valid(count>0 && count<128);
            // Pool non-overlapping instances within each emitter so the skin
            // and particles share the same 1024-entry GPU palette.
            std::vector<std::pair<int,size_t>> slots;
            auto spawn=[&](int start,size_t joint) {
                for(int i=0;i<count;++i) {
                    int life=std::max(1,int(std::round(30*(f(64)+jitter()*f(68)))));
                    int birth=start+(arc?i:0);
                    if(arc) life=std::min(life,ravenBursts.front()-birth);
                    XMFLOAT3 offset,velocity;
                    float speed=f(56)+jitter()*f(60);
                    auto direction=XMVectorSet(f(72)+jitter()*f(84),f(76)+jitter()*f(88),f(80)+jitter()*f(92),0);
                    XMStoreFloat3(&velocity,XMVector3Normalize(direction)*speed);
                    offset={f(28)*jitter(),f(32)*jitter(),f(36)*jitter()};
                    auto available=std::find_if(slots.begin(),slots.end(),[&](auto s){return s.first<=birth;});
                    auto index=available==slots.end()?pose.size():available->second;
                    data->bursts.push_back({index,joint,birth,life,offset,velocity,from,to,
                        (arc?ext[base+107]:channel(3))/255.f});
                    if(available!=slots.end()) {
                        available->first=birth+life;
                        continue;
                    }
                    slots.emplace_back(birth+life,index);
                    pose.emplace_back(XMMatrixIdentity());
                    auto corner=[&](float u,float v) {
                        Vertex vertex{{u-.5f,.5f-v,0},u,v,uint8_t(channel(0)),uint8_t(channel(1)),uint8_t(channel(2))};
                        vertex.joint=uint16_t(pose.size());
                        return vertex;
                    };
                    auto a=corner(0,0),b=corner(1,0),c=corner(0,1),d=corner(1,1);
                    part.triangles.push_back({a,b,c,texture});
                    part.triangles.push_back({b,d,c,texture});
                }
            };
            if(arc) spawn(0,anchor(3));
            else for(int t:ravenBursts) {
                spawn(t,anchor(3));
                spawn(t+4,anchor(11));
                spawn(t+8,anchor(21));
            }
        }
    };
    emit(45);
    emit(39);
    data->scenePoseSize=pose.size();
    packPalette(1);
}
Cinema::Cinema(const std::filesystem::path& archive,const std::filesystem::path& mods,const Room& field,int marker)
    : data(std::make_shared<Data>()),room(field) {
    auto it=std::find_if(room.markers.begin(),room.markers.end(),[&](auto& m){return m.id==unsigned(marker);});
    valid(!marker || it!=room.markers.end());
    if(marker) room.area=0x40000+marker;
    auto& actor=data->actors.emplace_back();
    if(marker) actor.root=XMMatrixRotationY(it->yaw)*XMMatrixTranslation(it->pos.x,it->pos.y,it->pos.z);
    pose.resize(room.rig.size());
    auto raw=load_asset(archive,mods,marker?19788:19786);
    load_actor(*this,actor,member0(raw.bytes));
    if(!marker && blackMarket(room.area) && ((room.worldCell>=1097 && room.worldCell<=1185) || (room.worldCell>=1307 && room.worldCell<=1342))) {
        constexpr std::pair<int,unsigned> cues[]={{1097,20718},{1099,20743},{1101,20728},
            {1102,20727},{1103,20732},{1104,20718},{1105,20739},{1106,20743},{1107,20741},
            {1108,20718},{1110,20738},{1112,20743},{1114,20744},{1123,20752},{1137,20744},
            {1148,20718},{1149,20735},{1155,20752},{1157,20734},{1170,20735},{1179,20718},
            {1307,20718},{1309,20734},{1314,20718},{1315,20735},{1320,20718},{1321,20735}};
        unsigned clip=20718;
        for(auto [line,file]:cues) if(room.worldCell>=line) clip=file;
        room.clips[0]=animation(member0(load_asset(archive,mods,clip).bytes),true);
    }
    if(!marker && blackMarket(room.area) && room.worldCell>=1082 && room.worldCell<=1096) {
        int line=room.worldCell;
        unsigned clip=line<1084?20718:line<1086?20735:line<1088?20757:line<1095?20718:20752;
        room.clips[0]=animation(member0(load_asset(archive,mods,clip).bytes),true);
    }
    if(!marker && room.area==17939 && room.worldCell>=2586 && room.worldCell<=2607) {
        int line=room.worldCell;
        unsigned clip=line<2590?20718:line<2592?20752:line<2600?20735:20757;
        room.clips[0]=animation(member0(load_asset(archive,mods,clip).bytes),true);
    }
    if(!marker && room.worldCell>=1017 && room.worldCell<=1073) {
        int line=room.worldCell;
        unsigned clip=line<1019?20718:line<1035?20735:line<1046?20752:line<1048?20744:
                      line<1050?20735:line<1052?20734:line<1056?20744:line==1056?20718:
                      line<1072?20743:line==1072?20734:20738;
        room.clips[0]=animation(member0(load_asset(archive,mods,clip).bytes),true);
    }
    if(!marker && room.worldCell>=945 && room.worldCell<=1000 && room.area!=18855) {
        const int line=room.worldCell;
        unsigned clip=line<=948?20718:line<=950?20748:line<=955?20752:line<=961?20719:
                      line<=970?20748:line<=980?20718:line<=982 || (line>=985 && line<=986) || line>=992?20735:20752;
        room.clips[0]=animation(member0(load_asset(archive,mods,clip).bytes),true);
    }
    if(!marker && room.area==17611 && room.worldCell>=941 && room.worldCell<=944)
        room.clips[0]=animation(member0(load_asset(archive,mods,room.worldCell<943?20748:20752).bytes),true);
    if(!marker && (room.area==18855 || (room.area==17613 && room.worldCell>=927 && room.worldCell<=930))) {
        int line=room.worldCell;
        unsigned clip=line<912?20735:line<=925?20748:line==927?20760:line==928?20727:line==929?20732:20718;
        room.clips[0]=animation(member0(load_asset(archive,mods,clip).bytes),true);
    }
    if(!marker && room.area==17535 && room.worldCell>=428 && room.worldCell<=444) {
        unsigned clip=room.worldCell<430?20735:room.worldCell<435 || room.worldCell>=443?20748:20732;
        auto talk=load_asset(archive,mods,clip);
        room.clips[0]=animation(member0(talk.bytes),true);
    }
    if(!marker && room.area==17921 && room.worldCell==4762)
        room.clips[0]=animation(member0(load_asset(archive,mods,20723).bytes),true);
    if(!marker && room.area==17607 && room.worldCell>=361 && room.worldCell<=372) {
        // Scripttc member 1, motion commands at 770, 811, 882 and 1034.
        unsigned clip=room.worldCell==361?20735:room.worldCell==366?20732:20752;
        auto talk=load_asset(archive,mods,clip);
        room.clips[0]=animation(member0(talk.bytes),true);
    }
    if(!marker && room.area==17607 && room.worldCell>=523 && room.worldCell<=544) {
        // Scripttc member 1, hero motions 5796, 5813, 5812, 5810 and 5812.
        unsigned clip=room.worldCell==523?20718:room.worldCell<531?20735:
                      room.worldCell==531 || room.worldCell>=540?20734:20732;
        auto talk=load_asset(archive,mods,clip);
        room.clips[0]=animation(member0(talk.bytes),true);
    }
    if(!marker && room.area==17673 && room.worldCell>=701 && room.worldCell<=709) {
        room.clips[0]=animation(member0(load_asset(archive,mods,room.worldCell<703?20752:20735).bytes),true);
    }
    if(!marker && room.area==17701 && room.worldCell>=679 && room.worldCell<=699) {
        int id=room.worldCell;
        unsigned motion=id==679?5796:id<=681?5813:id<=683?5830:id<=685?5812:id<=687?5830:
                        id<=689?5821:id<=691?5810:5813;
        room.clips[0]=animation(member0(load_asset(archive,mods,20718+motion-5796).bytes),true);
    }
    if(!marker && room.area==17671 && room.worldCell>=671 && room.worldCell<=678) {
        auto talk=load_asset(archive,mods,room.worldCell<673?20735:20752);
        room.clips[0]=animation(member0(talk.bytes),true);
    }
    if(!marker && room.area==17823 && room.worldCell>=1818 && room.worldCell<=1841)
        room.clips[0]=animation(member0(load_asset(archive,mods,room.worldCell<1839?20723:20727).bytes),true);
    if(!marker && diggins(room.area) && room.worldCell>=2492 && room.worldCell<=2552) {
        int line=room.worldCell;
        unsigned clip=line<2494?20734:line<=2498?20748:line>=2501 && line<=2503?20735:
                      line>=2548?20744:line>=2544?20718:line>=2528?20738:20718;
        room.clips[0]=animation(member0(load_asset(archive,mods,clip).bytes),true);
    }
    if(!marker && isTown(room.area)) for(auto& obj:room.objects) {
        if(!obj.modelFile) continue;
        auto& npc=data->actors.emplace_back();
        npc.root=XMMatrixRotationY(obj.yaw)*XMMatrixTranslation(obj.pos.x,obj.pos.y,obj.pos.z);
        auto model=load_asset(archive,mods,obj.modelFile);
        auto idle=load_asset(archive,mods,obj.idleFile);
        load_actor(*this,npc,member0(model.bytes));
        npc.clip=animation(member0(idle.bytes),true);
    }
    if(room.area==18855 || room.area==17793 || room.area==17803 || room.area==17823 || room.area==17893 || room.area==17917 || room.area==17945) {
        packPalette(room.rig.size());
    }
}
void Cinema::packPalette(size_t prefix) {
    // Evaluate the entire cast, then upload only joints referenced by vertices.
    std::vector<uint16_t> remap(pose.size());
    // Field objects (including TN14 chests) index room.rig directly
    // through part.bone. Keep that prefix intact when packing actors.
    std::fill_n(remap.begin(),prefix,uint16_t(1));
    // Animated translucent meshes and emitter quads use the same palette.
    auto joints=[&](auto visit) {
        auto scan=[&](auto& triangles) {
            for(auto& tri:triangles) for(auto* v:{&tri.a,&tri.b,&tri.c})
                if(v->joint) visit(v->joint);
        };
        scan(room.triangles);
        if(data->scenePoseSize) for(auto& part:room.flares) scan(part.triangles);
    };
    joints([&](auto joint){remap.at(joint-1)=1;});
    for(size_t i=0;i<remap.size();++i) if(remap[i]) {
        data->palette.push_back(i);
        remap[i]=uint16_t(data->palette.size());
    }
    if(data->palette.size()>1024) throw std::runtime_error("Cast palette "+std::to_string(data->palette.size()));
    joints([&](auto& joint){joint=remap.at(joint-1);});
}
void Cinema::townPilot(Point position,float angle,int motion,float phase,float dt,std::vector<XMMATRIX>& matrices) {
    auto& actor=data->actors.front();
    actor.root=XMMatrixRotationY(angle)*XMMatrixTranslation(position.x,position.y,position.z);
    if(motion!=data->motion) {
        actor.clip=room.clips.at(motion);
        data->motion=motion;
    }
    matrices.resize(pose.size());
    bool scripted=(diggins(room.area) && room.worldCell>=2492 && room.worldCell<=2552) || (blackMarket(room.area) && room.worldCell>=1307 && room.worldCell<=1342) || (room.worldCell>=945 && room.worldCell<=1185) || (room.area==17611 && room.worldCell>=941 && room.worldCell<=944) || room.area==18855 || (room.area==17613 && room.worldCell>=927 && room.worldCell<=930) || (room.area==17673 && room.worldCell>=701 && room.worldCell<=709) || (room.area==17701 && room.worldCell>=679 && room.worldCell<=699) || (room.area==17671 && room.worldCell>=671 && room.worldCell<=678) || (room.area==17607 && ((room.worldCell>=361 && room.worldCell<=372) ||
                                     (room.worldCell>=523 && room.worldCell<=544))) ||
                  (room.area==17535 && room.worldCell>=428 && room.worldCell<=444);
    actor.sample(scripted?std::min(data->elapsed,actor.clip.duration):std::fmod(phase,1.f)*actor.clip.duration,matrices);
    data->elapsed+=dt;
    for(size_t i=1;i<data->actors.size();++i) {
        auto& npc=data->actors[i];
        npc.sample(std::fmod(data->elapsed,npc.clip.duration),matrices);
    }
    if(!data->palette.empty()) {
        for(size_t i=0;i<data->palette.size();++i) matrices[i]=matrices[data->palette[i]];
        matrices.resize(data->palette.size());
    }
}
void Cinema::stageActor(const std::filesystem::path& archive,const std::filesystem::path& mods,int motion,float dt,std::vector<XMMATRIX>& matrices) {
    auto& actor=data->actors.front();
    if(data->motion!=motion) {
        valid(motion>=5968 && motion<=5998);
        auto raw=load_asset(archive,mods,20886+motion-5968);
        auto m=member0(raw.bytes);
        valid((get<uint16_t>(m,22)&32767)==motion);
        actor.clip=animation(m,true);
        data->motion=motion;
        data->elapsed=0;
    }
    matrices.resize(pose.size());
    actor.sample(data->elapsed,matrices);
    data->elapsed+=dt;
}
// EVPF_PachiCharaFaceStart / func_0057CAF0, 20 FACEANIM channels over 16 fields.
void Cinema::expression(const std::filesystem::path& archive,const std::filesystem::path& mods,int code,float dt) {
    if(!code) return;
    auto& a=data->actors.back();
    if(code!=a.faceId) {
        valid(code>=4900 && code<4918);
        auto pack=load_asset(archive,mods,18412);
        View fac;
        for(unsigned j=0;j<word(pack.bytes,8);++j) {
            size_t p=word(pack.bytes,12+4*j);
            if(word(pack.bytes,p)==0x434146) { fac=slice(pack.bytes,p,word(pack.bytes,p+4)); break; }
        }
        auto off=word(fac,12+4*(code-4900));
        auto anim=slice(fac,off,word(fac,off+8));
        valid(!std::memcmp(anim.data(),"FACEANIM",8) && get<uint16_t>(anim,12)==21);
        a.from=a.face;
        a.to={};
        for(int i=0;i<20;++i) {
            size_t p=16+8*i;
            valid(get<uint16_t>(anim,p)==i+6);
            size_t key=get<uint16_t>(anim,p+4)+2*anim[p+7];
            auto val=[&](int k){return get<int16_t>(anim,key+2*k)/16384.f;};
            if(anim[p+6]) {
                auto& d=a.to[i].p;
                d={val(1),val(2),val(3)};
                if(i>=6 && i<14 && d.x<0) for(auto& n:a.nodes) if(n.id==i+6) {
                    d.x*=n.scale.x; d.y*=n.scale.y; d.z*=n.scale.z;
                }
            } else a.to[i].q={val(1),val(2),val(3),val(4)};
        }
        a.faceId=code;
        a.blend=0;
    }
    a.blend=std::min(1.f,a.blend+dt*60.f/16.f);
    for(int j=0;j<20;++j) {
        auto& f=a.from[j]; auto& t=a.to[j];
        XMStoreFloat3(&a.face[j].p,XMVectorLerp(XMLoadFloat3(&f.p),XMLoadFloat3(&t.p),a.blend));
        XMStoreFloat4(&a.face[j].q,blend_rotation(XMLoadFloat4(&f.q),XMLoadFloat4(&t.q),a.blend));
    }
}
void Cinema::sample(float frame) {
    currentFrame=int(frame);
    if(data->scenePoseSize) {
        pose.resize(data->scenePoseSize);
        room.sceneUOffset.clear();
        room.sceneOpacity.clear();
    }
    if(!data->fades.empty()) {
        room.sceneOpacity.assign(pose.size(),1.f);
        for(auto& fade:data->fades) {
            auto& keys=fade.keys;
            auto right=std::upper_bound(keys.begin(),keys.end(),frame,[](float t,auto& k){return t<k.first;});
            auto left=right==keys.begin()?keys.begin():right-1;
            float a=left->second;
            if(right!=keys.end() && right!=left)
                a=std::lerp(a,right->second,(frame-left->first)/(right->first-left->first));
            room.sceneOpacity.at(fade.joint)=a;
        }
    }
    float time=frame/30.f;
    cameraLocal=data->path.tracks.empty()?XMMatrixIdentity():sample_track(data->path.tracks.at(0),time);
    cameraWorld=cameraLocal*data->camera;
    auto view=XMMatrixInverse(nullptr,cameraWorld)*XMMatrixScaling(-1,1,-1);
    for(int j=1;j<=2;++j) {
        XMFLOAT3 dir;
        XMStoreFloat3(&dir,XMVector3TransformNormal(XMLoadFloat3(&data->directions[j]),view));
        room.lights[j].direction={dir.x,dir.y,dir.z};
    }
    pose[0]=XMMatrixIdentity();
    for (auto& actor:data->actors) actor.sample(time,pose);
    for (auto& m:pose) m=m*view;
    for(auto& fx:data->flares) {
        bool active=fx.keys.empty();
        int birth=0;
        for(auto [t,on]:fx.keys) if(t<=currentFrame) { active=on; if(on) birth=t; }
        auto point=XMLoadFloat3(&fx.origin);
        if(fx.life) {
            int age=(currentFrame-birth-fx.delay)%fx.period;
            active=active && currentFrame>=birth+fx.delay && age<fx.life;
            if(!fx.uvKeys.empty()) {
                if(room.sceneUOffset.empty()) room.sceneUOffset.resize(pose.size());
                if(room.sceneOpacity.empty()) room.sceneOpacity.assign(pose.size(),1.f);
                float& u=room.sceneUOffset.at(fx.matrix);
                u=0;
                for(auto [t,x]:fx.uvKeys) if(t<=float(age)/fx.life) u=x;
            }
            point+=XMLoadFloat3(&fx.offset)+XMLoadFloat3(&fx.velocity)*(age/30.f);
        }
        auto pos=XMVector3TransformCoord(point,view);
        if(fx.anchor) pos=pose.at(fx.anchor).r[3]+XMVector3TransformNormal(point-XMLoadFloat3(&fx.origin),view);
        pose.at(fx.matrix)=active?XMMatrixTranslationFromVector(pos):XMMatrixTranslation(0,0,1);
    }
    if(!data->bursts.empty()) {
        room.sceneOpacity.assign(pose.size(),1.f);
        for(auto& fx:data->bursts) pose[fx.joint]=XMMatrixTranslation(0,0,1);
        for(auto& fx:data->bursts) {
            int age=currentFrame-fx.start;
            if(age<0 || age>=fx.life) continue;
            float fraction=float(age)/fx.life;
            auto delta=XMLoadFloat3(&fx.offset)+XMLoadFloat3(&fx.velocity)*(age/30.f);
            auto pos=pose[fx.anchor].r[3]+XMVector3TransformNormal(delta,view);
            float scale=2*std::lerp(fx.from,fx.to,fraction);
            pose[fx.joint]=XMMatrixScaling(scale,scale,1)*XMMatrixTranslationFromVector(pos);
            room.sceneOpacity[fx.joint]=fx.alpha*(1-fraction);
        }
    }
    if(data->scenePoseSize) {
        // Palette indices are increasing, so packing in place preserves unread entries.
        auto compact=[&](auto& values) {
            if(values.empty()) return;
            for(size_t i=0;i<data->palette.size();++i) values[i]=values.at(data->palette[i]);
            values.resize(data->palette.size());
        };
        compact(pose);
        compact(room.sceneOpacity);
        compact(room.sceneUOffset);
    }
}
