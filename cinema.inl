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
    std::vector<std::array<uint32_t,4>> weights;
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
            for (auto bits:weights[i]) {
                if (!(bits&255)) continue;
                unsigned index=(bits&255)/4-1;
                auto local=inverseBind.at(index)*pose.at(first+tracks.at(index));
                float w=std::bit_cast<float>(bits&~255u);
                valid(std::isfinite(w) && w>=0 && w<=1);
                m+=local*w;
            }
            pose[first+nodes.size()+i]=m;
        }
    }
};
void load_actor(Cinema& movie,Actor& actor,View mdl) {
    Room& room=movie.room;
    actor.first=movie.pose.size();
    size_t t=132+word(mdl,120),size=word(mdl,124);
    auto ids=load_textures(room,child(slice(mdl,t,size),22));
    auto model=child(slice(mdl,t+size,word(mdl,128)),16);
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
    std::map<std::array<uint32_t,4>,uint16_t> jointIds;
    auto geometries=chunks(child(model,26),15);
    for (auto atomic:chunks(model,20)) {
        auto item=child(atomic,1),geom=geometries.at(word(item,4));
        auto materials=material_list(room,geom,ids);
        auto ext=child(geom,3),mesh=child(ext,0x50e),nat=child(ext,0x510);
        auto skin=chunks(ext,0x116);
        if (!skin.empty() && actor.inverseBind.empty()) {
            auto s=child(skin.front(),1);
            valid(s.size()>=8 && s[4]==actor.tracks.size());
            for (int k=0;k<s[4];++k) actor.inverseBind.push_back(matrix(s,8+s[5]+k*64,16));
        }
        size_t off=16;
        for (unsigned k=0;k<word(mesh,4);++k) {
            auto n=word(nat,off);
            auto block=slice(nat,off+8,n);
            off+=8ull+n;
            auto mat=materials.at(word(mesh,16+8ull*k));
            size_t start=room.triangles.size();
            if (skin.empty()) {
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
                            auto [it,added]=jointIds.try_emplace(w,uint16_t(1+actor.first+actor.nodes.size()+jointIds.size()));
                            if (added) actor.weights.push_back(w);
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
    valid(movie.pose.size()<=768);
}
}
struct Cinema::Data {
    std::vector<Actor> actors;
    XMMATRIX camera;
    Clip path;
    struct Flare {
        size_t matrix;
        XMFLOAT3 origin;
        XMFLOAT3 velocity{},offset{};
        int life{},period{},delay{};
        std::vector<std::pair<int,bool>> keys;
    };
    std::vector<Flare> flares;
    int motion=-1;
    float elapsed{};
    std::array<XMFLOAT3,3> directions{};
};
Cinema::Cinema(const std::filesystem::path& archive,const std::filesystem::path& mods,int id,int preset,int seatMotion)
    : data(std::make_shared<Data>()) {
    // Native slots 8..12 are cockpit previews. Keep them separate from SNE IDs.
    valid(id>=0 && id<=26);
    bool bedroom=id==26;
    bool marie=bedroom || (id>=13 && id<=15);
    bool ark=id>=22 && id<=25;
    bool orphanage=id>=17 && id<=20;
    if(bedroom) id=19;
    else if(ark) id-=7;
    else if(orphanage) id-=6;
    else if(marie) id-=5;
    auto load=[&](unsigned i){return load_asset(archive,mods,i).bytes;};
    if (!marie && !orphanage && !ark && id>=8) {
        id-=3;
        // me010104m commands 1c, 22, 0d. Camera presets from func_00558DB0.
        bool soldier=id==5,fritz=id==8,radio=id==13 || id==18;
        auto table=load(2);
        size_t p=0x7f8f0+32*(preset>=0?preset:soldier?22:16);
        auto q=XMVectorSet(real(table,p+16),real(table,p+20),real(table,p+24),real(table,p+28));
        data->camera=XMMatrixRotationQuaternion(q)*XMMatrixTranslation(
            real(table,p),real(table,p+4)+(soldier?0.f:-.02f),real(table,p+8)+.08f);
        room.fov=39.598f;
        nearClip=.2f;
        room.area=0x30000+id+16*(preset+1);
        pose.resize(1);
        for (int n=0;n<2;++n) {
            auto& actor=data->actors.emplace_back();
            actor.root=XMMatrixIdentity();
            if (n) {
                int clipId=seatMotion?seatMotion:soldier?8948:fritz?6024:id==9?5865:id==6?5852:5876;
                auto motion=load(radio?get<uint16_t>(table,0x88224+2*(clipId-10670)):soldier?23797:fritz?20941+clipId-6024:20773+clipId-5852);
                auto m=member0(motion);
                valid((get<uint16_t>(m,22)&32767)==clipId);
                actor.clip=animation(m,true);
                frames=std::max(1,int(std::round(actor.clip.duration*30)));
            }
            auto raw=load(radio?(id==18?(n?19829:19772):(n?19797:19770)):n?(soldier?19822:fritz?19788:19786):(soldier?19764:fritz?19766:19762));
            load_actor(*this,actor,member0(raw));
        }
        return;
    }
    auto scenePack=load(bedroom?17346:ark?17284+id-15:id==14?17333:orphanage?17334+id-11:marie?17343+id-8:id<4?17311:id==4?17312:id==5?17313:17332);
    valid(word(scenePack,0)==0x47524d);
    size_t off=word(scenePack,12+4*((marie || orphanage || ark)?0:id<4?id:id<6?0:id-6));
    auto s=slice(scenePack,off,word(scenePack,off+4));
    valid(word(s,0)==unsigned(id));
    frames=get<uint16_t>(s,8);
    auto cmd=word(s,72);
    valid(get<uint16_t>(s,cmd)==73+id+(id>=12) && !get<uint16_t>(s,cmd+2));
    sound=17049+get<uint16_t>(s,cmd)-73;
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
        } else valid(fx.id==22 || fx.id==21);
        screens.push_back(fx);
    }
    auto motion=[&](int a) {
        auto bytes=load(get<uint16_t>(bmap,0x88224+2*(a-10670)));
        auto m=member0(bytes);
        valid(get<uint16_t>(m,22)==a);
        return animation(m,true);
    };
    for (int j=0;j<get<uint16_t>(s,18);++j) {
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
        valid(get<int16_t>(s,p+2)==(j?1:0) && get<int16_t>(s,p+4)==-1);
        auto c=get<std::array<uint8_t,3>>(s,p+8);
        room.lights[j].color={c[0]/255.f,c[1]/255.f,c[2]/255.f};
        if(j) {
            auto q=XMVectorSet(real(s,p+24),real(s,p+28),real(s,p+32),real(s,p+36));
            XMStoreFloat3(&data->directions[j],XMVector3Rotate(XMVectorSet(0,0,-1,0),XMQuaternionNormalize(q)));
        }
    }
    room.area=0x20000+id;
    auto pack=load(bedroom?19184:ark?(id==15?19155:id==16?19163:id==17?19173:19178):id==14?19149:orphanage?(id==11?19110:id==12?19115:19131):marie?(id==8?19087:id==9?19097:19107):id<4?19021:id==4?19047:id==5?19059:19073);
    world(room,member0(pack));
    pose.resize(1);
    for (auto& tri:room.triangles) for (auto* v:{&tri.a,&tri.b,&tri.c}) v->joint=1;
    for (int i=0;i<get<uint16_t>(s,10);++i) {
        size_t p=word(s,40)+32*i;
        unsigned model=get<uint16_t>(s,p);
        if(model==30389 || model==30386 || model==30380 || model==10033 || (model>=10037 && model<=10040) || model==10044 || model==10045 || model==30373 || (model>=30355 && model<=30358) || model==30327 || model==30344 || model==30350 || model==10025 || model==10026 || model==10031 || model==10032 || (model>=10034 && model<=10036)) {
            // RP PrtStd emitters. The texture reference follows the
            // standard emitter block. Each frame indexes one visibility channel.
            Bytes clump,dict,timing;
            if(model>=30000) {
                auto pack=load(model==30389?19186:model==30386?19175:model==30380?19158:model==30373?19134:model>=30355?19099+model-30355:model==30327?19025:model==30344?19066:19083);
                auto m=member0(pack);
                size_t size=word(m,124);
                auto tex=slice(m,132,size),body=slice(m,132+size,word(m,128));
                dict.assign(tex.begin(),tex.end()); clump.assign(body.begin(),body.end());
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
                int life=std::max(1,int(std::round(real(ext,base+64)*30)));
                int spacing=std::max(1,int(std::round(real(ext,base+40)*30)));
                int batch=std::clamp(int(word(ext,base+48)),1,8);
                int count=std::min({int(word(ext,base)),(life+spacing-1)/spacing*batch,32});
                if(orphanage) count=std::min(count,2);
                valid(count>0 && pose.size()+count<=768);
                auto& particles=room.flares.emplace_back();
                particles.pass=field_pass(tags.at(node));
                for(int slot=0;slot<count;++slot) {
                    fx.matrix=pose.size();
                    if(word(ext,base)>1) {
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
        bool cockpit=model==21107;
        if (model>=10000 && !cockpit) continue;
        int anim=get<int16_t>(s,p+2);
        auto& actor=data->actors.emplace_back();
        actor.root=transform(s,p+4);
        if (anim>=0) actor.clip=motion(anim);
        auto raw=load(get<uint16_t>(bmap,cockpit?0x85570:0x85306-324*2+2*model));
        auto m=member0(raw);
        valid(get<uint16_t>(m,32)==(cockpit?1147:model));
        load_actor(*this,actor,m);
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
    std::cout<<"Scene "<<id<<" frames "<<frames<<" cues "<<cues.size()<<" matrices "<<pose.size()<<std::endl;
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
    if(!marker && isTown(room.area)) for(auto& obj:room.objects) {
        if(!obj.modelFile) continue;
        auto& npc=data->actors.emplace_back();
        npc.root=XMMatrixRotationY(obj.yaw)*XMMatrixTranslation(obj.pos.x,obj.pos.y,obj.pos.z);
        auto model=load_asset(archive,mods,obj.modelFile);
        auto idle=load_asset(archive,mods,obj.idleFile);
        load_actor(*this,npc,member0(model.bytes));
        npc.clip=animation(member0(idle.bytes),true);
    }
}
void Cinema::townPilot(Point position,float angle,int motion,float phase,float dt,std::vector<XMMATRIX>& matrices) {
    auto& actor=data->actors.front();
    actor.root=XMMatrixRotationY(angle)*XMMatrixTranslation(position.x,position.y,position.z);
    if(motion!=data->motion) {
        actor.clip=room.clips.at(motion);
        data->motion=motion;
    }
    matrices.resize(pose.size());
    actor.sample(std::fmod(phase,1.f)*actor.clip.duration,matrices);
    data->elapsed+=dt;
    for(size_t i=1;i<data->actors.size();++i) {
        auto& npc=data->actors[i];
        npc.sample(std::fmod(data->elapsed,npc.clip.duration),matrices);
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
            point+=XMLoadFloat3(&fx.offset)+XMLoadFloat3(&fx.velocity)*(age/30.f);
        }
        auto pos=XMVector3TransformCoord(point,view);
        pose.at(fx.matrix)=active?XMMatrixTranslationFromVector(pos):XMMatrixTranslation(0,0,1);
    }
}
