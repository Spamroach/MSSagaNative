    // Compact GLB projection for SUB's read-only eligibility query. Member
    // zero is the selected pilot. Preserve the original six mount indices.
    struct EquipmentQuery {
        using u8=uint8_t;
        using u32=uint32_t;
        struct GlbRec1DA8 {
            struct { u16 type,part; } unk22[6];
            u16 unk52[10];
        } unk1DA8[1]{};
        struct GlbRecBFA8 { u8 unkE,unkF; u32 unk10; } unkBFA8[440]{};
        struct GlbRecF6A8 { u8 unk0; } unkF6A8[412]{};
        struct { u8 unk1F; u16 unk20; } unk22FC[983]{};
        u8 unkB89[1]{};
        struct { u8 unk0; } unkB90[1]{};
        std::array<std::array<u16,52>,13> glb_sobiJoken{};
        struct SubWinSobiHenko { u8 memberNo,slot,oldType,oldPart; u16 part,type; } proposed{};
        struct SbmEquipResult { u8 memberNo,slot,pad[6]; s32 val[4]; u8 end[8]; };
        void SubWinNaibu_SetMsSobi(SubWinSobiHenko* h) { proposed=*h; }
        void SubWinNaibu_GetSobiHenkaryo(SubWinSobiHenko* h,s32*) { proposed=*h; }
        void SNDDRV_StartSound(int) {}
        struct Answer {
            int code{};
            u16 items[3]{};
            int slots[2]{};
        };
        bool project(unsigned gear,int hand=-1,Answer* conflict=nullptr) {
            proposed.slot=255;
            int code=SBMF_GlbAddEquipment(0,gear,0,0,hand,conflict?conflict->items:nullptr,
                                         nullptr,conflict?conflict->slots:nullptr,0);
            if(conflict) conflict->code=code;
            if(code!=-1 || proposed.slot>=6) return false;
            unk1DA8[0].unk22[proposed.slot]={proposed.type,proposed.part};
            return true;
        }
#define GLB_DATA this
#include "equipment_recovered.inl"
#undef GLB_DATA
        Answer query(int id) {
            Answer answer;
            answer.code=SBMF_GlbQueryEquipment(0,id,answer.items,answer.slots);
            return answer;
        }
        void select(const Starter& ms,const SuitBuild* build) {
            auto& unit=unk1DA8[0];
            for(int i=0;i<6;++i) unit.unk22[i]={ms.positions[i],ms.mounts[i]};
            if(build && build->present()) std::copy_n(build->parts.begin(),10,unit.unk52);
            else {
                std::copy_n(ms.parts.begin(),6,unit.unk52);
                std::fill_n(unit.unk52+6,4,u16(0xffff));
            }
        }
    };
