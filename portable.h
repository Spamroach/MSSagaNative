#pragma once
#include <filesystem>
#include <array>
#include <string>
#include <system_error>

namespace portable {
namespace fs=std::filesystem;
inline constexpr unsigned version=1002; // major * 1,000,000 + minor * 1,000 + patch
inline bool disc(const fs::path& dir) {
    std::error_code ec;
    return !dir.empty() && fs::file_size(dir/"SLUS_212.70",ec)==2944224 &&
           fs::file_size(dir/"AFSLIST0.AFS",ec)==1606543360;
}
inline fs::path findDisc(const fs::path& app,const fs::path& saved) {
    // A local copy travels with a portable installation. Never scan unrelated drives.
    for(auto& path:std::array<fs::path,4>{app/"disc_extracted",app,saved,app/"game"})
        if(disc(path)) return path;
    for(auto dir=app.parent_path();!dir.empty() && dir!=dir.root_path();dir=dir.parent_path())
        if(disc(dir/"disc_extracted")) return dir/"disc_extracted";
    return saved;
}
inline constexpr auto help="Select the folder containing SLUS_212.70 and AFSLIST0.AFS from the US disc. "
    "Extract the ISO first. If the files are already there, check the region and file sizes.";
}
