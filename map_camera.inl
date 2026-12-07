// Small host views for BMAP's normal field camera. The current playable
// character is a mobile suit (NPC 0x44C). Script cameras are handled separately.
struct MapView {
    struct FmapMapData {
        int type,unk11,camArea;
        float camOfs[3],camFov,camNear,camFar,camRotA[4],camRotB[4];
        float camDirA[2],camDirB[2],camDirMid[2],unk74,unk78;
    } mapData{};
    struct FmapTaskWork { int unk68,flags,camera[1]; } workData{};
    struct Task { FmapTaskWork* state; } task{&workData}, *FMAP_glb_task_info=&task;
    struct FmapNpc { float pos[3]; } FMAP_glb_player{};
    struct B3dV3d { float x,y,z; } D_0058DDE0{0,1,0};
    struct Matrix { B3dV3d pos,at; } matrix{};
    struct B3dCamera { Matrix* matrix; float unk34,unk38,unk3C,unk40,unk54; } output{&matrix};
    struct Camera { int target=-1,moved{}; float unk20[4],unk30[4],unk80[4],unk90[4],blend{}; } FMAP_glb_camera{};
    float D_0058DB90[4]{0,0,1,1}; // US bmap_dll, VA 0x58DB90
    int func_00534038(int) const { return 0; }
    FmapMapData* FMAP_maddress(int) { return &mapData; }
    FmapNpc* FMAP_getNpcData(int,int id,int) { return id==(mapData.type==1?1:0x44c)?&FMAP_glb_player:nullptr; }
    int FMAP_ChkID(int id) const { return id==0x44c?1:-1; }
    B3dCamera* B3D_GetCamera(int) { return &output; }
    void B3D_SetMatrixLookAt(Matrix* m,B3dV3d* at,B3dV3d*) { m->at=*at; }
    void sceVu0ApplyMatrix(float* out,float m[4][4],const float* v) {
        for(int i=0;i<4;++i) out[i]=m[0][i]*v[0]+m[1][i]*v[1]+m[2][i]*v[2]+m[3][i]*v[3];
    }
    float sceVu0InnerProduct(const float* a,const float* b) {
        return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
    }
    void sceVu0Normalize(float* out,const float* v) {
        float n=std::sqrt(sceVu0InnerProduct(v,v));
        for(int i=0;i<3;++i) out[i]=n>0?v[i]/n:0;
        out[3]=1;
    }
#pragma warning(push)
#pragma warning(disable:4244 4305)
#include "camera_recovered.inl"
#pragma warning(pop)
    CameraPose evaluate(const Room& r,Point player) {
        auto& c=r.camera;
        auto& m=mapData;
        m.type=c.type; m.unk11=c.mode;
        m.camOfs[0]=r.eye.x; m.camOfs[1]=r.eye.y; m.camOfs[2]=r.eye.z;
        m.camFov=r.fov; m.camNear=c.nearPlane; m.camFar=c.farPlane;
        m.unk74=c.zoomStart; m.unk78=c.zoomRate;
        std::copy(c.a.begin(),c.a.end(),m.camRotA);
        std::copy(c.b.begin(),c.b.end(),m.camRotB);
        FMAP_glb_player={{player.x,player.y,player.z}};
        func_00534E18();
        func_005302E0();
        // Mode 0 keeps the initialized view window instead of invoking the mode 1 zoom helper.
        if(!m.unk11) output.unk3C=std::tan(m.camFov*3.1415927f/360.f);
        auto from=matrix.pos,to=matrix.at;
        float x=to.x-from.x,z=from.z-to.z;
        return {{from.x,from.y,from.z},std::atan2(x,z),std::atan2(to.y-from.y,std::hypot(x,z)),
                256.f/output.unk3C,output.unk34,output.unk38};
    }
};

void audit_cameras(const std::filesystem::path& archive,const std::filesystem::path& mods) {
    // US AFSLIST0: 432 dnNNaNN descriptors interleaved with scene archives.
    unsigned maps=0,points=0,limited=0;
    for (unsigned i=17953;i<=18815;i+=2) {
        if (archive_entry(archive,i).size==4) continue;
        auto data=load_asset(archive,mods,i).bytes;
        Room room;
        read_camera(room,data);
        ++maps;
        limited+=room.camera.a[3]!=3;
        auto half=[&](size_t p){return data.at(p)+256*data.at(p+1);};
        size_t start=(168ull+2ull*half(160)*half(162)+3)&~size_t(3);
        for (unsigned j=0;j<data[152];++j) {
            Point at{};
            size_t offset=start+32ull*j+4;
            if (offset+sizeof(at)>data.size()) throw std::runtime_error("Bad MAP arrival offset");
            std::memcpy(&at,data.data()+offset,sizeof(at));
            auto shot=MapView{}.evaluate(room,at);
            if (!std::isfinite(shot.angle+shot.pitch+shot.focal) || shot.focal<=0 ||
                shot.nearClip<=0 || shot.nearClip>1 || shot.farClip<=shot.nearClip)
                throw std::runtime_error("Invalid dungeon camera at AFS "+std::to_string(i));
            ++points;
        }
    }
    if (maps!=426 || limited!=402 || !points) throw std::runtime_error("Incomplete dungeon camera audit");
    std::cout<<"BMAP cameras: "<<maps<<" dungeon maps, "<<limited<<" limited, "<<points<<" arrivals\n";
}
