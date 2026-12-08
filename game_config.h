#pragma once
#include "assets.h"
#include <array>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <stdexcept>

namespace gamecfg {
using Values=std::array<uint8_t,7>;
inline Values values{},defaults{},counts{};
inline std::atomic_bool mono{false};
inline std::filesystem::path path;
inline bool valid(const Values& v) {
    for(size_t i=0;i<v.size();++i) if(v[i]>=counts[i]) return false;
    for(int i=1;i<=3;++i) for(int j=1;j<i;++j) if(v[i] && v[i]==v[j]) return false;
    return true;
}
inline void load(const Bytes& sub,const std::filesystem::path& file) {
    // SUB func_00688568, D_006AE100 and D_006AE110.
    for(unsigned i=0;i<7;++i) {
        counts[i]=sub.at(0x35f80+i);
        defaults[i]=sub.at(0x35f90+i);
    }
    if(counts!=Values{3,4,4,4,2,2,2} || !valid(defaults))
        throw std::runtime_error("Invalid SUB config tables");
    path=file;
    values=defaults;
    if(!path.empty()) {
        std::ifstream in(path);
        std::string tag, digits;
        if(in>>tag>>digits && tag=="MSCONFIG1" && digits.size()==7) {
            Values v{};
            for(unsigned i=0;i<7;++i) v[i]=uint8_t(digits[i]-'0');
            if(valid(v)) values=v;
        }
    }
    mono=values[6]!=0;
}
inline bool apply(const Values& v) {
    if(!valid(v)) return false;
    if(!path.empty() && values!=v) {
        auto tmp=path;
        tmp+=".tmp";
        std::ofstream out(tmp);
        out<<"MSCONFIG1 ";
        for(auto n:v) out<<int(n);
        out<<'\n';
        out.close();
        if(!out) return false;
        std::error_code ec;
        std::filesystem::rename(tmp,path,ec);
        if(ec) return false;
    }
    values=v;
    mono=v[6]!=0;
    return true;
}
inline int shortcut(unsigned pad) {
    for(int i=1;i<=3;++i) {
        constexpr unsigned buttons[]{0,0x80,4,8};
        if(pad && buttons[values[i]]==pad) return i;
    }
    return 0;
}
}
