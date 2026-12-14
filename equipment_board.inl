    // Piece keys 0..3 are the original TITLE slots. The two salvage
    // assignments use 4..5. A zero coordinate keeps pre-grid saves readable.
    #include "equipment_inventory.inl"
    using Board=equipment_grid::Board;
    using Cell=equipment_grid::Cell;
    std::array<std::array<uint8_t,2>,39> boardSizes{};
    std::array<uint16_t,12> boardItems{};
    std::array<uint8_t,12> draft{};
    Board board{};
    int boardPilot{},piece{},held=-1,bx{},by{};
    const uint8_t* shapeOf(unsigned id) const {
        auto shape=global.at(table(4)+32*half(global,item(id)+32)+28);
        size_t offset=0x2e570+8*shape; // AFS 5, glb_sobiPiece
        if(shape==255 || offset+8>sub.size()) throw std::runtime_error("Invalid equipment shape");
        return sub.data()+offset;
    }
    static int packedCell(int x,int y) { return 1+x+8*y; }
    int findPiece(Cell c) const {
        for(int i=0;i<12;++i)
            if(boardItems[i]==c.item && draft[i]==packedCell(c.x,c.y)) return i;
        return -1;
    }
    // Checkpoint decoding checks packed origins without access to the disc.
    // At field entry, replay every positioned copy using SUB's actual masks
    // and the board dimensions of the body that followed the pilot swap.
    bool restoreSavedBuilds(const std::filesystem::path& archive,const std::filesystem::path& mods) {
        try {
            restoreBuilds();
            // Legacy quick assignments may have neither coordinates nor added gear.
            validateAssignedGear(global,*story,exclusions);
            for(int id=0;id<11;++id) {
                if(story->layout[id]==Story::Layout{} && story->added[id]==Story::Loadout{}) continue;
                // Vargas keeps his board while temporarily away after Astona's call.
                if(id==5 || (id==9 && !story->bazuliJoined()) || (id==10 && !story->vargasReturned())) return false;
                if(sub.empty()) sub=load_asset(archive,mods,5).bytes;
                if(!setupBoard(id)) return false;
                for(int i=0;i<6;++i)
                    if(story->layout[id][i] && boardItems[i]==vacant) return false;
            }
        } catch(const std::out_of_range&) { return false; }
          catch(const std::runtime_error&) { return false; }
        return true;
    }
    bool setupBoard(int id) {
        auto& b=suit(id);
        auto source=b.present()?b.templateId():unsigned(id);
        auto dims=boardSizes.at(half(global,item(profile(id).parts[0])+32));
        board={dims[0],dims[1]};
        browsing=choosingHand=false; pendingKey=-1; handChoice=0;
        targets.clear(); displacedGear={-1,-1,0};
        listGear();
        boardPilot=id; held=-1; piece=-1; boardItems.fill(vacant);
        std::copy_n(story->layout[id].begin(),6,draft.begin());
        for(int i=0;i<6;++i) {
            auto& mount=story->added[id][i];
            if(mount.item) boardItems[6+i]=mount.item;
            draft[6+i]=mount.origin;
        }
        if(source!=SuitBuild::fromStock) {
            auto record=table(1)+124*source;
            for(int i=0;i<4;++i) {
                auto gear=half(global,record+36+4*i);
                if((b.present() && (b.detached()&(1u<<i))) || !removableGear(gear)) continue;
                boardItems[i]=gear;
                if(!draft[i]) draft[i]=uint8_t(packedCell(half(global,record+58+4*i),half(global,record+60+4*i)));
            }
        }
        for(int i=0;i<2;++i) if(story->owner[i]==Story::ownerCode(id)) boardItems[i+4]=Story::weapon[i];
        for(int i=0;i<12;++i) {
            if(boardItems[i]==vacant) { draft[i]=0; continue; }
            if(piece<0) piece=i;
            int p=draft[i]-1;
            if(p>=0 && !board.place(boardItems[i],shapeOf(boardItems[i]),p%8,p/8)) return false;
        }
        return true;
    }
    void boardInput(SDL_Keycode key,int dx,int dy,bool ok,bool back) {
        if(!targets.empty()) {
            if(back || key==SDLK_TAB || key==SDLK_M) { targets.clear(); sound::play(0xfe); return; }
            return chooseGridTarget(dy,ok);
        }
        if(back || key==SDLK_TAB || key==SDLK_M) {
            if(held>=0 || browsing || choosingHand) setupBoard(boardPilot);
            else mode=Equip;
            sound::play(0xfe); return;
        }
        if(browsing) return browseGear(dy,ok);
        if(choosingHand) {
            if(dx || dy) { handChoice^=1; sound::play(0xfc); }
            if(ok) finishGear(handChoice);
            return;
        }
        if(held<0 && dx>0) { browsing=true; sound::play(0xfd); return; }
        if(held<0 && key==SDLK_R) return removeGear();
        if(held<0 && (key==SDLK_Q || key==SDLK_E)) {
            for(int step=1;step<=11;++step) {
                int id=(boardPilot+(key==SDLK_Q?-step:step)+11)%11;
                if(id==0 || (id==2 && joined() && !story->fritzAway()) ||
                   (id==1 && story->aeonActive()) || (id==3 && story->tremmieJoined()) ||
                   (id==4 && story->gavengerJoined()) || (id==6 && story->liFangJoined()) ||
                   (id==7 && story->reznerJoined()) || (id==8 && (story->halActive() || story->halRejoined()))) {
                    if(!setupBoard(id)) { mode=Equip; feedback="Invalid equipment layout."; }
                    break;
                }
            }
            sound::play(0xfc); return;
        }
        if(piece<0) return;
        if(held<0) {
            if(int step=dy?dy:dx) {
                do { piece=(piece+12+step)%12; } while(boardItems[piece]==vacant);
                sound::play(0xfc);
            }
            if(!ok) return;
            held=piece;
            int p=draft[piece]-1;
            bx=p<0?0:p%8; by=p<0?0:p/8;
            if(p>=0) board.take(bx,by);
            draft[piece]=0;
            sound::play(0xfd); return;
        }
        bx=std::clamp(bx+dx,0,int(board.cols)-1);
        by=std::clamp(by+dy,0,int(board.rows)-1);
        if(!ok) return;
        Cell hit;
        auto shape=shapeOf(boardItems[held]);
        if(!board.fits(shape,bx,by,&hit)) { sound::play(0xff); return; }
        int displaced=hit.item==vacant?-1:findPiece(hit);
        if(hit.item!=vacant && displaced<0) throw std::runtime_error("Missing equipment origin");
        if(displaced>=0) board.take(hit.x,hit.y);
        if(!board.place(boardItems[held],shape,bx,by)) throw std::runtime_error("Equipment placement failed");
        draft[held]=uint8_t(packedCell(bx,by));
        piece=held; held=displaced;
        if(held<0 && pendingKey>=6) {
            auto id=boardItems[pendingKey];
            if(displacedGear.position==3 || displacedGear.position==4)
                finishGear(displacedGear.position-3);
            else if(equipment.unkBFA8[equipment.unk22FC[id].unk20].unkE==3) {
                choosingHand=true; sound::play(0xfd);
            } else finishGear(-1);
            return;
        }
        if(held<0) {
            std::copy_n(draft.begin(),6,story->layout[boardPilot].begin());
            for(int i=0;i<6;++i) story->added[boardPilot][i].origin=draft[6+i];
        }
        else { piece=held; draft[held]=0; bx=hit.x; by=hit.y; }
        sound::play(0xfd);
    }
    void drawBoard(std::string& help) {
        help=held<0?"Q/E: pilot    Up/Down: select    Confirm: move    Back: exit":
                    "Arrows: move    Confirm: place    Back: undo move";
        panel(8,55,496,352);
        text(22,68,pilotLabel(boardPilot)+"  /  "+suitLabel(boardPilot,profile(boardPilot).parts[0]),gold,9,21);
        text(398,69,std::to_string(board.cols)+" x "+std::to_string(board.rows),sky,9,20);
        constexpr SDL_Color colors[]={{62,137,189,255},{151,102,189,255},{48,154,142,255},
            {183,104,79,255},{123,143,65,255},{90,98,182,255}};
        int row=0;
        if(!targets.empty()) drawGridTargets();
        else if(browsing) drawGearList();
        else for(int i=0;i<12;++i) if(boardItems[i]!=vacant) {
            int y=113+36*row++;
            if(piece==i) fill(266,y-3,227,27,{57,86,119,255});
            fill(271,y+1,15,15,colors[i%6]);
            text(293,y,name(boardItems[i]),i==piece?gold:white,7,17);
            if(!draft[i] && held!=i) text(293,y+17,"Unplaced",sky,6,14);
        }
        if(!browsing && targets.empty() && !row) text(271,119,"No removable equipment",dim,7,17);
        for(int y=0;y<board.rows;++y) for(int x=0;x<board.cols;++x) {
            auto cell=board.grid[y][x];
            int idx=cell.item==vacant?-1:findPiece(cell);
            fill(22+x*29,111+y*29,27,27,idx<0?SDL_Color{21,43,68,255}:colors[idx%6]);
            if(idx>=0 && idx==piece) fill(30+x*29,119+y*29,10,10,gold);
        }
        if(held>=0) {
            auto shape=shapeOf(boardItems[held]);
            Cell hit;
            bool fits=board.fits(shape,bx,by,&hit);
            for(int i=0;i<8;++i) for(int j=0;j<8;++j)
                if((shape[i]&(128>>j)) && bx+j<board.cols && by+i<board.rows)
                    fill(25+(bx+j)*29,114+(by+i)*29,21,21,fits?gold:red);
            text(22,369,!fits?"Cannot place here":hit.item==vacant?"Place equipment":"Swap with "+name(hit.item),fits?gold:white,8,18);
        } else if(!targets.empty()) {
            help="Up/Down: select    Confirm: replace    Back: cancel";
            text(22,369,"Select a mount to free for "+name(availableGear[inventoryRow]),sky,7,17);
        } else if(browsing) {
            help="Up/Down: select    Confirm: pick up    Back: cancel";
            text(22,369,"Inventory   /   Free copies",sky,8,18);
        } else if(choosingHand) {
            help="Left/Right: hand    Confirm: equip    Back: cancel";
            text(22,369,handChoice?"Right hand      > Left hand":"> Right hand      Left hand",gold,8,18);
        } else if(piece>=0 || !availableGear.empty())
            text(22,369,piece>=0?"Right: add equipment    R: return to inventory":"Right: add equipment",sky,8,18);
        else text(22,369,"Select a piece to change its position.",sky,8,18);
        if(!feedback.empty()) help=feedback;
    }
