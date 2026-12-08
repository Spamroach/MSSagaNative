// TMAP conversations use the same MD2 text renderer as field events.
struct TownVisit {
    std::deque<Page> lines;
    std::vector<unsigned> stock;
    unsigned rate{};
    int cursor{};
    bool selling{}, confirming{}, trading{};
    std::string title;
    bool inn=false;
    std::array<unsigned,2> rates{};
    int service[4]{};
    bool afterDialogue=false;
    void openInn(const std::filesystem::path& archive,Page& page,int index) {
        *this={};
        page={};
        std::ifstream exe(archive.parent_path()/"SLUS_212.70",std::ios::binary);
        std::array<uint16_t,5> row{};
        auto site=townFacilities[index];
        if(!exe.seekg(0x3b85f0-0xff000+10*index).read(reinterpret_cast<char*>(row.data()),sizeof(row)) ||
           row[3]!=site.actor || row[4]!=site.map)
            throw std::runtime_error("Invalid inn row");
        inn=true;
        rates={row[0],row[1]};
        page.speaker=index==11?"Marie":"Inn";
        auto add=[&](int id,std::string text) {
            service[page.lines.size()]=id;
            page.choices.push_back(page.lines.size());
            page.lines.push_back(std::move(text));
        };
        // TownNaibu_TopMenuSelectChk: signed negative prices hide that service.
        if(row[0]<32768) add(0,"Stay and repair   "+std::to_string(row[0])+" G");
        if(row[1]<32768) add(1,"Rest   "+std::to_string(row[1])+" G");
        add(2,"Save");
        add(3,"Cancel");
    }
    void innInput(SDL_Keycode key,bool accept,Camp& camp,DungeonEvents& script,std::optional<Page>& prompt) {
        auto& page=*prompt;
        if(key==SDLK_Z || key==SDLK_ESCAPE || (accept && service[page.selection]==3)) {
            prompt.reset(); inn=false; sound::play(0xfe); return;
        }
        if(key==SDLK_UP || key==SDLK_DOWN) {
            page.moveChoice(key==SDLK_UP?-1:1);
            sound::play(0xfc);
        }
        if(!accept) return;
        auto& s=script.story;
        unsigned price=rates.at(service[page.selection]);
        if(s.credits<price) { page.speaker="Inn - Not enough G"; sound::play(0xff); return; }
        // TownNaibu_ShukuhakuShuri repairs incapacitated units too. Kyukei skips them.
        bool stay=service[page.selection]==0;
        auto recover=[&](uint16_t& hp,int maximum) { if(stay || hp) hp=uint16_t(maximum); };
        // TMAP ShukuhakuShuri / Kyukei both refill TP. Rest skips KO pilots.
        if(stay || s.hp) s.spentTp[0]=0;
        if(camp.joined() && !s.fritzAway() && (stay || s.fritzHp)) s.spentTp[2]=0;
        if(s.thirdActive() && (stay || s.thirdHp())) s.spentTp.at(s.thirdId())=0;
        recover(s.hp,camp.maxFor(0));
        if(camp.joined() && !s.fritzAway()) recover(s.fritzHp,camp.maxFor(1));
        if(s.halRejoined()) recover(s.halHp,camp.hal.maxHp(s.halUpgrade));
        if(s.aeonActive()) recover(s.aeonHp,camp.aeon.maxHp(s.aeonUpgrade));
        if(s.tremmieJoined()) recover(s.tremmieHp,camp.tremmie.maxHp(s.tremmieUpgrade));
        if(s.gavengerJoined()) recover(s.gavengerHp,camp.gavenger.maxHp(s.gavengerUpgrade));
        s.credits-=price;
        script.paidInn();
        camp.refresh();
        sound::play(0x45);
        prompt.reset(); inn=false;
    }
    void open(const std::filesystem::path& archive,const std::filesystem::path& mods,
              const FieldObject& npc,unsigned area,Camp& camp,Page& prompt,unsigned storyMessage=0) {
        *this={};
        int index=facilityRow(area);
        if(index>=0 && townFacilities[index].actor==npc.id) {
            if(area!=17939 || !npc.message) { openInn(archive,prompt,index); return; }
            afterDialogue=true;
        }
        unsigned file=storyMessage?25631:falldust(area)?25689:tohai(area)?25677:blackMarket(area)?25683:portMarley(area)?25653:eisengrad(area)?25659:angelia(area)?(npc.shop==0?25579:25647):npc.shop!=0xffff?25595:(area==5 || area>=17939)?25725:25671;
        lines=DungeonEvents::townMessage(load_asset(archive,mods,file).bytes,storyMessage?storyMessage:npc.message,camp.pilot);
        prompt=lines.front();
        lines.pop_front();
        title=prompt.speaker;
        if(npc.shop==0xffff) return;
        // US SLUS glb_shop and 12-entry merchandise rows.
        std::ifstream exe(archive.parent_path()/"SLUS_212.70",std::ios::binary);
        auto read=[&](unsigned address) {
            uint16_t value{};
            if(!exe.seekg(address-0xff000).read(reinterpret_cast<char*>(&value),2))
                throw std::runtime_error("Cannot read US shop records");
            return unsigned(value);
        };
        unsigned row=0x3b7f58+8*npc.shop;
        if(read(row+4)!=npc.id) throw std::runtime_error("Wrong shopkeeper");
        rate=read(row+2);
        for(unsigned i=0;i<12;++i) {
            unsigned id=read(0x3b7500+24*npc.shop+2*i);
            if(id<camp.bag.items.size()) stock.push_back(id);
        }
    }
    static unsigned reserved(const Camp& c,unsigned id) {
        unsigned n=unsigned(std::count(c.unit.parts.begin(),c.unit.parts.end(),id));
        for(int i=0;i<2;++i) if(Story::weapon[i]==id && c.story->owner[i]) ++n;
        return n;
    }
    static int value(const Camp& c,unsigned id) { return int(c.wordAt(c.global,c.item(id)+36)); }
    std::vector<unsigned> list(const Camp& c) const {
        if(!selling) return stock;
        std::vector<unsigned> ids;
        for(auto id:c.order) if(c.bag.items.at(id)>reserved(c,id) && value(c,id)>0) ids.push_back(id);
        return ids;
    }
    void input(SDL_Keycode key,bool accept,Camp& c,std::optional<Page>& prompt) {
        bool cancel=key==SDLK_Z || key==SDLK_ESCAPE;
        if(cancel && !confirming) {
            *this={}; prompt.reset(); sound::play(0xfe); return;
        }
        if(!trading) {
            if(!accept) return;
            if(!lines.empty()) { prompt=lines.front(); lines.pop_front(); return; }
            if(stock.empty()) { prompt.reset(); return; }
            trading=true;
            accept=false;
        }
        if(!confirming && (key==SDLK_LEFT || key==SDLK_RIGHT)) { selling=!selling; cursor=0; }
        auto ids=list(c);
        int count=int(ids.size());
        if(!confirming && count) {
            int delta=(key==SDLK_DOWN)-(key==SDLK_UP);
            cursor=(cursor+count+delta)%count;
        }
        auto& money=c.story->credits;
        auto price=[&](unsigned id) {
            int base=value(c,id);
            return base<0?-1:selling?base/2:int(int64_t(base)*rate/100);
        };
        std::string result;
        if(cancel) confirming=false;
        else if(accept && count) {
            unsigned id=ids[cursor];
            auto& qty=c.bag.items.at(id);
            int cost=price(id);
            if(cost<0) result="Unavailable";
            else if(!selling && qty>=99) result="Inventory full";
            else if(!selling && cost>money) result="Insufficient funds";
            else if(selling && unsigned(cost)>Story::maxCredits-money) result="Credit limit";
            else if(!confirming) confirming=true;
            else {
                if(selling) c.story->addCredits(cost); else money-=cost;
                qty=uint8_t(qty+(selling?-1:1));
                c.refresh();
                result=selling?"Sold":"Purchased";
                sound::play(0x10a);
                confirming=false;
                ids=list(c);
                count=int(ids.size());
                cursor=std::max(0,std::min(cursor,count-1));
            }
        }
        auto& page=prompt.emplace();
        page.speaker=title+"   "+std::to_string(money)+" G";
        page.lines={selling?"< SELL >":"< BUY >"};
        if(count) {
            auto id=ids[cursor];
            page.lines.push_back(std::to_string(cursor+1)+"/"+std::to_string(count)+"  "+c.name(id));
            page.lines.push_back(std::to_string(price(id))+" G    Owned "+std::to_string(c.bag.items.at(id)));
        } else page.lines.push_back("Nothing to sell.");
        page.lines.push_back(confirming?"Confirm transaction?":result.empty()?"Up/Down: Browse   Left/Right: Buy/Sell":result);
    }
};
