// func_0011C020 / func_0011F920. Read integer properties in the
// frame's RenderWare User Data plugin. The ELF blend table at 0x3B3ED8
// maps mode 1 to SRCALPHA/INVSRCALPHA and 3 to SRCALPHA/ONE.
MaterialPass field_pass(View frame) {
    MaterialPass pass{true};
    for(auto block:chunks(frame,0x11f)) {
        size_t p=4;
        auto stringValue=[&]() {
            auto n=word(block,p);
            auto value=slice(block,p+4,n);
            p+=4+n;
            return name(value);
        };
        for(unsigned j=0;j<word(block,0);++j) {
            auto key=stringValue();
            auto type=word(block,p),count=word(block,p+4);
            p+=8;
            if(type==3) {
                for(unsigned k=0;k<count;++k) stringValue();
                continue;
            }
            valid((type==1 || type==2) && count<=(block.size()-p)/4);
            if(type==1 && count) {
                auto value=word(block,p);
                if(key=="Alpha") pass.alpha=value!=0;
                if(key=="Blend") pass.additive=value==3;
                if(key=="zmask") pass.noDepthWrite=value!=0;
            }
            p+=4ull*count;
        }
    }
    return pass;
}

// RenderWare clumps shared by MEFFECT and animated dungeon props.
void field_model(Room& room,View raw,View motion,View dictionary,Point origin,int delay,int object) {
    auto ids=load_textures(room,child(dictionary,22));
    auto model=child(raw,16), frames=child(model,14), records=child(frames,1);
    auto tags=chunks(frames,3), geometries=chunks(child(model,26),15);
    size_t baseBone=room.rig.size();
    auto clip=animation(motion,true);
    std::map<unsigned,int> tracks;
    for (size_t j=0;j<tags.size();++j) {
        int parent=get<int32_t>(records,4+j*56+48), track=-1;
        valid(parent>=-1 && parent<int(j));
        for (auto h:chunks(tags[j],0x11e)) {
            for (unsigned k=0;k<word(h,8);++k)
                tracks[word(h,20+12*k)]=int(word(h,24+12*k));
            track=tracks.at(word(h,4));
            valid(track>=0 && size_t(track)<clip.tracks.size());
        }
        room.rig.push_back({parent<0?-1:int(baseBone)+parent,track});
    }
    room.effects.push_back({baseBone,room.rig.size(),origin,std::move(clip),delay,object});
    for (auto atomic:chunks(model,20)) {
        auto item=child(atomic,1),geom=geometries.at(word(item,4)), data=child(geom,1);
        valid(word(item,0)<tags.size());
        auto& part=room.suit.emplace_back(Part{int(baseBone+word(item,0)),{}});
        if(object<0 || !room.objects.at(object).chest()) {
            auto tag=tags.at(word(item,0));
            part.pass=field_pass(tag);
            if(object>=0) {
                auto node=word(child(tag,0x11e),4);
                room.rig.at(part.bone).beaconPulse=node==2 || node==3;
            }
        }
        auto materials=material_list(room,geom,ids);
        if (word(data,0)==0x101004f) {
            auto ext=child(geom,3),mesh=child(ext,0x50e),nat=child(ext,0x510);
            size_t offset=16;
            for (unsigned i=0;i<word(mesh,4);++i) {
                unsigned n=word(nat,offset);
                strips(part.triangles,slice(nat,offset+8,n),materials.at(word(mesh,16+8ull*i)));
                offset+=8ull+n;
            }
        } else {
            unsigned format=word(data,0);
            valid((format==0x1004f || format==0x10037 || format==0x1000f || format==0x4b) && word(data,12)==1);
            size_t n=word(data,8),count=word(data,4);
            size_t uv=16+((format&8)?4*n:0),faces=uv+((format&4)?8*n:0),positions=faces+8*count+24;
            auto vertex=[&](unsigned i) {
                valid(i<n);
                auto p=positions+12*i;
                std::array<uint8_t,4> col{225,225,225,255};
                if(format&8) col=get<std::array<uint8_t,4>>(data,16+4*i);
                if(format==0x4b) return Vertex{{real(data,p),real(data,p+4),real(data,p+8)},
                    .5f,.5f,31,36,253,0,col[3]};
                return Vertex{{real(data,p),real(data,p+4),real(data,p+8)},
                              real(data,uv+8*i),real(data,uv+8*i+4),col[0],col[1],col[2],0,col[3]};
            };
            for (size_t i=0;i<count;++i) {
                auto p=faces+8*i;
                part.triangles.push_back({vertex(get<uint16_t>(data,p+2)),vertex(get<uint16_t>(data,p)),
                    vertex(get<uint16_t>(data,p+6)),materials.at(get<uint16_t>(data,p+4))});
            }
        }
    }
}

// BMAP FMAP_ChkID kind 5. The object table at 0x586FF8 selects a
// one-based texture variant for MEFFECT 3. A zero entry has no effect.
void encounter_model(Room& room, const std::filesystem::path& archive,
                     const std::filesystem::path& mods, unsigned id, Point origin) {
    auto overlay=load_asset(archive,mods,2);
    View b=overlay.bytes;
    constexpr unsigned base=0x516a80;
    int variant=-1;
    for (size_t p=0x586ff8-base;get<int16_t>(b,p)!=-1;p+=4) {
        if (get<uint16_t>(b,p)==id) { variant=get<int16_t>(b,p+2)-1; break; }
    }
    if (variant<0) return;
    valid(variant<3);
    // MEFFECT_SozaiRegist -> set, part and file tables.
    auto file=[&](unsigned layer,unsigned slot) {
        unsigned part=word(b,0x5a3670-base+(3*5+layer)*4);
        valid(part<128 && slot<6);
        unsigned entry=word(b,0x5a2a58-base+(part*6+slot)*4);
        valid(entry<0x1b2);
        return load_asset(archive,mods,get<uint16_t>(b,0x5a2538-base+2*entry));
    };
    auto layer=[&](unsigned kind,unsigned anim,unsigned tex,int delay) {
        auto raw=file(kind,0), motion=file(kind,anim), dictionary=file(kind,tex);
        auto first=room.suit.size();
        field_model(room,raw.bytes,motion.bytes,dictionary.bytes,origin,delay,-1);
        if(kind==2) return;
        // BMAP 00564B30 / 00566F48. The relocated pointer table at
        // 005988F0 in the US field save selects nodes 2, 3 and 8.
        auto tags=chunks(child(child(raw.bytes,16),14),3);
        for(size_t i=first;i<room.suit.size();++i) {
            auto index=room.suit[i].bone;
            auto node=word(child(tags.at(index-room.effects.back().first),0x11e),4);
            auto& bone=room.rig.at(index);
            if(kind==0 && node==4) bone.scrollV=true;
            if(node!=2 && node!=3 && node!=8) continue;
            for(int frame=0;frame<60;++frame) {
                auto& key=bone.glow.emplace_back();
                if(kind==0) {
                    auto offset=node==2?0x5a4068:node==3?0x5a4338:0x5a4608;
                    key.scale=get<Point>(b,offset-base+frame*12);
                    if(node==8 && (frame<16 || frame>=58)) key.alpha=0;
                } else {
                    // 00564E30 / 00567020. Each flash has its own start tick.
                    int local=(frame+60-delay)%60;
                    key.alpha=local<18 ? b[0x5a4050-base+local]/255.f : 0.f;
                    if(local<18) key.scale=get<Point>(b,0x5a48d8-base+local*12);
                }
            }
        }
    };
    // func_00566470: main diamond, four staggered flashes and the ring.
    layer(0,1,2+variant,-1);
    for (int k=0;k<4;++k) layer(1,1,2,get<uint8_t>(b,0x5a49b0-base+k));
    layer(2,4,1+variant,-1);
}

// FMAP_ChkID kinds 3 and 9. Match the actor to its BMAP asset variant
// and the 12-byte EVMF_GetItemBoxInfo entry in the room message archive.
void field_object(Room& room,const std::filesystem::path& archive,const std::filesystem::path& mods,View actor) {
    unsigned id=get<uint16_t>(actor,2);
    auto point=[&](size_t p){return Point{real(actor,p),real(actor,p+4),real(actor,p+8)};};
    Point pos=point(24),offset=point(48);
    int index=int(room.objects.size());
    auto& obj=room.objects.emplace_back(FieldObject{id,pos,{pos.x+offset.x,pos.y+offset.y,pos.z+offset.z},
        real(actor,20),real(actor,40),real(actor,12)});
    auto overlay=load_asset(archive,mods,2);
    View b=overlay.bytes;
    constexpr size_t base=0x516a80;
    if(id==1203 || id==1229 || id==1230 || id==1231) return;
    if(!obj.chest()) {
        // MEFFECT 4, part 7, blue save point (D_00587510[2745].param == 0).
        auto part=word(b,0x5a3670-base+4*20);
        auto file=[&](int slot) {
            auto n=word(b,0x5a2a58-base+part*24+4*slot);
            valid(n<434);
            return load_asset(archive,mods,get<uint16_t>(b,0x5a2538-base+n*2));
        };
        auto model=file(0),clip=file(1),textures=file(2);
        field_model(room,model.bytes,clip.bytes,textures.bytes,pos,-1,index);
        return;
    }
    unsigned variant=id<=0x86a?0:1;
    for(size_t p=0x586a18-base;get<int16_t>(b,p)!=-1;p+=4)
        if(get<uint16_t>(b,p)==id) { variant=get<uint16_t>(b,p+2); break; }
    valid(variant<8);
    auto file=load_asset(archive,mods,get<uint16_t>(b,0x59bfe0-base+variant*2));
    auto mdl=slice(file.bytes,word(file.bytes,12),word(file.bytes,4)-word(file.bytes,12));
    valid(word(mdl,0)==0x4c444d);
    size_t tx=132+word(mdl,120),clump=tx+word(mdl,124);
    field_model(room,slice(mdl,clump,word(mdl,128)),mdl,slice(mdl,tx,word(mdl,124)),pos,-1,index);
    auto msg=load_asset(archive,mods,diggins(room.area)?25615:room.area==17945?25635:lostCity(room.area)?25503:dn25(room.area)?25571:tunnel(room.area)?25499:village(room.area)?25619:allianceBase(room.area)?25495:wyvern(room.area)?25483:miningBase(room.area)?25479:taiga(room.area)?25519:dn11(room.area)?25515:dn10(room.area)?25511:dn24(room.area)?25567:dn23(room.area)?25563:pirateBase(room.area)?25487:dn13(room.area)?25523:fortVerde(room.area)?25507:moonArk(room.area)?25475:25543);
    View m=msg.bytes;
    valid(word(m,8)==4);
    for(size_t p=word(m,24);p+12<=m.size();p+=12) {
        if(get<uint16_t>(m,p)!=id) continue;
        obj.item=get<uint16_t>(m,p+4);
        obj.quantity=get<uint16_t>(m,p+6);
        obj.message=get<uint16_t>(m,p+8);
        if(m[p+3]==2) obj.key=get<uint16_t>(m,p+10);
        if(obj.message==4724 && m[p+2]==5) {
            obj.quantity=obj.item;
            obj.item=0;
            return;
        }
        valid(obj.item<983 && obj.quantity && obj.quantity<=99 && m[p+2]<=4);
        obj.fullSuit=m[p+2]==4;
        auto global=load_asset(archive,mods,14);
        auto name=slice(global.bytes,word(global.bytes,20)+40*obj.item,30);
        for(auto c:name) { if(!c) break; obj.name+=char(c); }
        return;
    }
    throw std::runtime_error("Missing G System 01 item box record");
}
