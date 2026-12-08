#pragma once
#include <filesystem>
#include <memory>

namespace sound {
struct Mixer;
struct Session {
    Session(const std::filesystem::path& archive,const std::filesystem::path& mods,bool smoke);
    ~Session();
    Session(const Session&)=delete;
    Session& operator=(const Session&)=delete;
    void verify();
private:
    std::unique_ptr<Mixer> device;
};
int currentMusic();
void preload(int id);
void music(int id,int from=127,int to=127,int ticks=0);
void play(int id);
void hover(bool on);
void testCue(int id,bool pause=false);
}
