#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "preferences.h"
#include <algorithm>
#include <fstream>
#include <format>
#include <iomanip>
#include <set>

namespace prefs {
void Settings::bind(size_t row, SDL_Scancode key) {
    auto it=std::find(keys.begin(),keys.end(),key);
    if (it!=keys.end()) *it=keys.at(row);
    keys.at(row)=key;
}
static fs::path fromUtf8(const std::string& text) {
    return fs::path(std::u8string(text.begin(),text.end()));
}
fs::path file() {
    auto dir=SDL_GetPrefPath("MSSaga","MSSagaPC");
    if (!dir) throw std::runtime_error(SDL_GetError());
    auto path=fromUtf8(dir);
    SDL_free(dir);
    return path / "launcher.cfg";
}
static std::string utf8(const fs::path& p) {
    auto u=p.u8string();
    return {u.begin(),u.end()};
}
Settings load(const fs::path& path) {
    Settings s;
    std::ifstream in(path,std::ios::binary);
    std::string tag, name;
    if (!(in>>tag>>s.height>>s.samples>>s.linear>>s.fullscreen>>s.loose>>std::quoted(name))
        || (tag!="MSPC1" && tag!="MSPC2" && tag!="MSPC3") || std::find(std::begin(heights),std::end(heights),s.height)==std::end(heights)
        || (s.samples!=1 && s.samples!=2 && s.samples!=4 && s.samples!=8)) return {};
    s.disc=fromUtf8(name);
    std::set<int> used;
    for (auto& key:s.keys) {
        // The first 30 keys predate Party, then MSPC3 adds viewer rotation.
        auto row=&key-s.keys.data();
        if((tag=="MSPC1" && row>=30) || (tag=="MSPC2" && row>=31)) {
            if(!used.contains(key)) { used.insert(key); continue; }
            for(auto candidate:{SDL_SCANCODE_M,SDL_SCANCODE_P,SDL_SCANCODE_F3,SDL_SCANCODE_F4})
                if(!used.contains(candidate)) { key=candidate; break; }
            if(used.contains(key)) for(int i=SDL_SCANCODE_A;i<=SDL_SCANCODE_F12;++i)
                if(!used.contains(i) && *SDL_GetScancodeName(SDL_Scancode(i))) { key=SDL_Scancode(i); break; }
            used.insert(key); continue;
        }
        int code;
        if (!(in>>code) || code<=0 || code>=SDL_SCANCODE_COUNT || !used.insert(code).second
            || !*SDL_GetScancodeName(SDL_Scancode(code))) return {};
        key=SDL_Scancode(code);
    }
    while (in>>std::quoted(name)) {
        auto pack=fromUtf8(name);
        if (!name.empty() && pack==pack.filename() && name!="." && name!=".." &&
            name.find_first_of(":/\\")==std::string::npos) s.packs.push_back(pack);
    }
    return s;
}
void save(const fs::path& path,const Settings& s) {
    auto tmp=path;
    tmp+=std::format(".{}.tmp",GetCurrentProcessId());
    std::ofstream out(tmp,std::ios::binary);
    out<<"MSPC3 "<<s.height<<' '<<s.samples<<' '<<s.linear<<' '<<s.fullscreen<<' '<<s.loose
       <<'\n'<<std::quoted(utf8(s.disc))<<'\n';
    for (auto key:s.keys) out<<int(key)<<' ';
    out<<'\n';
    for (auto& name:s.packs) out<<std::quoted(utf8(name))<<'\n';
    out.close();
    if (!out || !MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        throw std::runtime_error("Cannot save launcher settings.");
    }
}
fs::path asset(const fs::path& root,unsigned index) {
    auto name=std::format("{:05}.bin",index);
    for (auto& pack:current.packs) {
        auto p=root/pack/"afs"/name;
        if (fs::is_regular_file(p)) return p;
    }
    return current.loose ? root/"afs"/name : fs::path{};
}
bool poll(SDL_Event* event) {
    if (!SDL_PollEvent(event)) return false;
    if (event->type==SDL_EVENT_KEY_DOWN || event->type==SDL_EVENT_KEY_UP) {
        auto it=std::find(current.keys.begin(),current.keys.end(),event->key.scancode);
        event->key.key=it==current.keys.end() ? SDLK_UNKNOWN : actions[it-current.keys.begin()].key;
    }
    return true;
}
std::array<bool,SDL_SCANCODE_COUNT> held(const bool* physical) {
    std::array<bool,SDL_SCANCODE_COUNT> result{};
    for (size_t i=0;i<current.keys.size();++i) result[actions[i].original]=physical[current.keys[i]];
    return result;
}
}
