// Exercise the real dialog and runtime settings without touching the player's profile.
#include "launcher.cpp"
#include "game_config.h"
#include <fstream>
#include <iostream>

static void require(bool value,const char* reason) {
    if (!value) throw std::runtime_error(reason);
}
// Optional client-area captures for reviewing resource layout at the current DPI.
static void capture(int index) {
    if (!SDL_getenv("MSSAGA_LAUNCHER_SHOTS")) return;
    RECT r{};
    GetClientRect(form,&r);
    auto dc=CreateCompatibleDC(nullptr);
    BITMAPINFO bmi{};
    bmi.bmiHeader={sizeof(BITMAPINFOHEADER),r.right,-r.bottom,1,32,BI_RGB};
    void* data=nullptr;
    auto bitmap=CreateDIBSection(dc,&bmi,DIB_RGB_COLORS,&data,nullptr,0);
    auto old=SelectObject(dc,bitmap);
    SetWindowPos(form,nullptr,-30000,-30000,0,0,SWP_NOACTIVATE|SWP_NOSIZE|SWP_NOZORDER|SWP_SHOWWINDOW);
    RedrawWindow(form,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_UPDATENOW);
    FillRect(dc,&r,GetSysColorBrush(COLOR_BTNFACE));
    // Print siblings from back to front so the tab background stays behind its controls.
    auto last=GetWindow(GetWindow(form,GW_CHILD),GW_HWNDLAST);
    for (auto c=last;c;c=GetWindow(c,GW_HWNDPREV)) {
        if (!(GetWindowLong(c,GWL_STYLE)&WS_VISIBLE)) continue;
        RECT box{};
        GetWindowRect(c,&box);
        MapWindowPoints(nullptr,form,reinterpret_cast<POINT*>(&box),2);
        int save=SaveDC(dc);
        IntersectClipRect(dc,box.left,box.top,box.right,box.bottom);
        SetViewportOrgEx(dc,box.left,box.top,nullptr);
        SendMessage(c,WM_PRINT,WPARAM(dc),PRF_CLIENT|PRF_ERASEBKGND|PRF_CHILDREN|PRF_NONCLIENT);
        RestoreDC(dc,save);
    }
    GdiFlush();
    auto surface=SDL_CreateSurfaceFrom(r.right,r.bottom,SDL_PIXELFORMAT_XRGB8888,data,r.right*4);
    auto dest=paths.config.parent_path()/std::format("tab{}.bmp",index);
    require(surface && SDL_SaveBMP(surface,dest.string().c_str()),"Capture failed");
    SDL_DestroySurface(surface);
    SelectObject(dc,old);
    DeleteObject(bitmap);
    DeleteDC(dc);
}
static void switchTab(int index,int control) {
    auto tab=item(IDC_TABS);
    TabCtrl_SetCurSel(tab,index);
    NMHDR n{tab,IDC_TABS,TCN_SELCHANGE};
    SendMessage(form,WM_NOTIFY,IDC_TABS,LPARAM(&n));
    require(GetWindowLong(item(control),GWL_STYLE)&WS_VISIBLE,"Page hidden");
}
int wmain(int argc,wchar_t** argv) try {
    if (argc!=2 || !fs::create_directory(argv[1])) throw std::runtime_error("Supply a new test directory");
    Paths test{fs::path(argv[1])/"sample.cfg",fs::path(argv[1])/"mods"};
    for (auto name:{L"A",L"B pack",L"\u30c6\u30b9\u30c8"}) {
        auto dir=test.mods/name/"afs";
        fs::create_directories(dir);
        std::ofstream(dir/"00001.bin")<<"test";
    }
    // Exercise the on-disk config independently of the player profile.
    Bytes sub(0x35f97);
    gamecfg::Values counts{3,4,4,4,2,2,2}, defaults{1,0,0,3,1,1,0};
    std::copy(counts.begin(),counts.end(),sub.begin()+0x35f80);
    std::copy(defaults.begin(),defaults.end(),sub.begin()+0x35f90);
    auto file=test.config.parent_path()/"game.cfg";
    gamecfg::load(sub,file);
    gamecfg::Values custom{2,1,2,3,0,0,1};
    require(gamecfg::apply(custom),"Config save");
    gamecfg::load(sub,file);
    require(gamecfg::values==custom && gamecfg::mono,"Config reload");
    require(gamecfg::apply(defaults),"Config replace");
    std::ofstream(file)<<"MSCONFIG1 2113000";
    gamecfg::load(sub,file);
    require(gamecfg::values==defaults && !gamecfg::mono,"Invalid config fallback");
    SetProcessDPIAware();
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_LISTVIEW_CLASSES|ICC_TAB_CLASSES};
    InitCommonControlsEx(&controls);

    auto open=[&] {
        require(CreateDialogParam(GetModuleHandle(nullptr),MAKEINTRESOURCE(IDD_LAUNCHER),
            nullptr,dialog,LPARAM(&test))!=nullptr,"Dialog creation failed");
        releases::result(portable::version+1);
        require(releases::nextVersion==portable::version+1 && IsWindowEnabled(item(IDC_UPDATE)),"No update offered");
        releases::result(portable::version);
        require(!releases::nextVersion,"Current version offered an update");
        releases::result(0);
        require(!releases::nextVersion && IsWindowEnabled(item(IDC_UPDATE)),"Offline retry unavailable");
        releases::start(false);
    };
    open();
    require(selection(IDC_RES)==3 && selection(IDC_AA)==0 && selection(IDC_FILTER)==0,"Bad defaults");
    require(!prefs::file().empty(),"Profile unavailable");
    capture(0);
    switchTab(3,IDC_TOOL);
    require(!IsWindowEnabled(item(IDC_TEST)) && selection(IDC_TOOL)==0,"Tests must default off");
    select(IDC_TOOL,dev::Scene); updateTool(); select(IDC_TARGET,11);
    require(testArgs()==L" --dev 3 11 0 0" && targets.size()==48 && targets.back().id==49,"Direct scene selection");
    capture(3);
    if(fs::is_regular_file(discFolder()/"AFSLIST0.AFS")) {
        select(IDC_TOOL,dev::Map); updateTool();
        require(targets.front().text.find(L"WORLD01")!=std::wstring::npos,"HAICHI map names");
        capture(4);
        select(IDC_TOOL,dev::Camera); updateTool();
        require(targets.size()==259 && testArgs()==L" --dev 7 5 1 0","STEST camera list");
        capture(5);
        select(IDC_TOOL,dev::Battle); updateTool();
        require(targets.size()==491 && testArgs()==L" --dev 2 0 1 0","Encounter list");
        capture(6);
        select(IDC_TOOL,dev::Music); updateTool();
        require(targets.size()==71,"Music list");
        select(IDC_TOOL,dev::Effect); updateTool();
        require(targets.size()==66,"Effect list");
    }
    select(IDC_TOOL,dev::StoryTest); updateTool(); select(IDC_OPTION,155);
    require(testArgs()==L" --dev 6 4 156 0","Story selection");
    select(IDC_TOOL,0); updateTool(); switchTab(0,IDC_RES);
    SetDlgItemText(form,IDC_DATA,L"C:\\Game files\\\u30c6\u30b9\u30c8");
    select(IDC_RES,1); select(IDC_AA,2); select(IDC_FILTER,1); select(IDC_MODE,1);
    switchTab(1,IDC_KEYS);
    capture(1);
    require(selected(keys)==0 && !(GetWindowLong(item(IDC_RES),GWL_STYLE)&WS_VISIBLE),"Keyboard page");
    auto assign=[](int pos,SDL_Scancode code) {
        focusRow(keys,pos);
        auto idx=SendMessage(item(IDC_KEY),CB_FINDSTRINGEXACT,-1,LPARAM(keyName(code).c_str()));
        require(idx!=CB_ERR,"Missing key");
        select(IDC_KEY,int(idx));
        SendMessage(form,WM_COMMAND,MAKEWPARAM(IDC_KEY,CBN_SELCHANGE),LPARAM(item(IDC_KEY)));
    };
    assign(0,SDL_SCANCODE_DOWN);
    require(settings.keys[1]==SDL_SCANCODE_UP,"Swap failed");
    SendMessage(form,WM_COMMAND,IDC_RESET,0);
    require(settings.keys==prefs::Settings{}.keys,"Reset failed");
    assign(0,SDL_SCANCODE_T);
    assign(4,SDL_SCANCODE_J);
    assign(30,SDL_SCANCODE_P);
    assign(31,SDL_SCANCODE_U);
    assign(32,SDL_SCANCODE_O);
    switchTab(2,IDC_PACKS);
    capture(2);
    require(names.size()==3 && !ListView_GetCheckState(packs,0),"Mod discovery");
    for (int i=0;i<3;++i) ListView_SetCheckState(packs,i,TRUE);
    SendMessage(form,WM_COMMAND,IDC_LOWER,0);
    CheckDlgButton(form,IDC_LOOSE,BST_UNCHECKED);
    SendMessage(form,WM_COMMAND,IDC_SAVE,0);
    DestroyWindow(form);
    open();
    require(selection(IDC_RES)==1 && selection(IDC_AA)==2 && selection(IDC_FILTER)==1 &&
            selection(IDC_MODE)==1 && prefs::load(test.config).disc==L"C:\\Game files\\\u30c6\u30b9\u30c8","Settings reload");
    require(names[0]=="B pack" && ListView_GetCheckState(packs,2) && settings.packs.size()==3,"Pack order");
    prefs::current=settings;
    require(prefs::asset(test.mods,1)==test.mods/"B pack/afs/00001.bin","Conflict resolution");
    require(prefs::asset(test.mods,12).empty(),"Loose toggle");
    ListView_SetCheckState(packs,0,FALSE);
    SendMessage(form,WM_COMMAND,IDC_REFRESH,0);
    SendMessage(form,WM_COMMAND,IDC_SAVE,0);
    prefs::current=prefs::load(test.config);
    require(prefs::asset(test.mods,1)==test.mods/"A/afs/00001.bin","Disabled pack");
    bool physical[SDL_SCANCODE_COUNT]{};
    physical[SDL_SCANCODE_T]=true;
    require(prefs::held(physical)[SDL_SCANCODE_UP],"Held movement");
    physical[SDL_SCANCODE_U]=true;
    require(prefs::held(physical)[SDL_SCANCODE_J],"Viewer binding");
    for(int n:{30,31}) {
        auto legacy=test.config.parent_path()/"previous.cfg";
        std::ofstream out(legacy);
        out<<(n==30?"MSPC1 ":"MSPC2 ")<<"720 1 0 0 0 \"disc folder\" ";
        for(int i=0;i<n;++i) out<<int(settings.keys[i])<<" ";
        out<<"\"B pack\"";
        out.close();
        auto migrated=prefs::load(legacy);
        require(migrated.height==720 && migrated.packs.size()==1 && migrated.packs[0]=="B pack" &&
                std::equal(migrated.keys.begin(),migrated.keys.begin()+n,settings.keys.begin()) &&
                std::count(migrated.keys.begin(),migrated.keys.end(),SDL_SCANCODE_J)==1,
                "Legacy binding migration");
    }
    require(SDL_Init(SDL_INIT_EVENTS),"Events failed");
    SDL_Event event{};
    event.type=SDL_EVENT_KEY_DOWN;
    event.key.scancode=SDL_SCANCODE_J;
    require(SDL_PushEvent(&event) && prefs::poll(&event) && event.key.key==SDLK_RETURN,"Confirm binding");
    event.key.scancode=SDL_SCANCODE_P;
    require(SDL_PushEvent(&event),"Menu event");
    require((prefs::poll(&event) || prefs::poll(&event)) && event.key.key==SDLK_M,"Party binding");
    DestroyWindow(form);
    SDL_Quit();
    std::cout<<"PASS launcher pages, settings, bindings, priority, toggles\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<"\n";
    return 1;
}
