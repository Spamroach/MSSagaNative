#define UNICODE
#define _UNICODE
#define NOMINMAX
#include <algorithm>
#include <bit>
#include <format>
#include "preferences.h"
#include <windows.h>
#include <commctrl.h>
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#include <shobjidl.h>
#include <wrl/client.h>
#include <filesystem>
#include <stdexcept>
#include <system_error>
#include "app_icon.h"

namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;

static fs::path app_directory() {
    std::wstring path(32768, L'\0');
    auto size = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (!size || size >= path.size()) throw std::runtime_error("Cannot locate the launcher");
    path.resize(size);
    return fs::path(path).parent_path();
}

static void browse(HWND owner) {
    ComPtr<IFileOpenDialog> picker;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&picker))))
        throw std::runtime_error("Cannot open the Windows folder picker");
    DWORD flags;
    if (FAILED(picker->GetOptions(&flags)) ||
        FAILED(picker->SetOptions(flags | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM)))
        throw std::runtime_error("Cannot configure the folder picker");
    auto hr = picker->Show(owner);
    if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return;
    ComPtr<IShellItem> item;
    PWSTR path = nullptr;
    if (FAILED(hr) || FAILED(picker->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
        throw std::runtime_error("Cannot read the selected folder");
    SetDlgItemTextW(owner, IDC_DATA, path);
    CoTaskMemFree(path);
}

struct Paths { fs::path config, mods; };
static Paths paths;
static prefs::Settings settings;
static HWND form, keys, packs;
static std::vector<fs::path> names;
static bool updating;
static HWND item(int id) { return GetDlgItem(form,id); }
static int selection(int id) { return int(SendMessage(item(id),CB_GETCURSEL,0,0)); }
static void select(int id,int pos) { SendMessage(item(id),CB_SETCURSEL,pos,0); }
static void add(int id,const wchar_t* text) {
    SendMessage(item(id),CB_ADDSTRING,0,LPARAM(text));
}
static void page() {
    int active=TabCtrl_GetCurSel(item(IDC_TABS));
    for (auto child=GetWindow(form,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)) {
        int id=GetDlgCtrlID(child);
        if (id==IDC_MODS) id=410;
        if (id>=200 && id<500) ShowWindow(child,id/100==active+2 ? SW_SHOW : SW_HIDE);
    }
    InvalidateRect(form,nullptr,TRUE);
}
static void column(HWND list,int index,const wchar_t* name,int width) {
    LVCOLUMN col{};
    col.mask=LVCF_TEXT|LVCF_WIDTH;
    col.pszText=const_cast<wchar_t*>(name);
    col.cx=width;
    ListView_InsertColumn(list,index,&col);
}
static void row(HWND list,int index,const wchar_t* name) {
    LVITEM entry{};
    entry.mask=LVIF_TEXT;
    entry.iItem=index;
    entry.pszText=const_cast<wchar_t*>(name);
    ListView_InsertItem(list,&entry);
}
static void focusRow(HWND list,int index) {
    ListView_SetItemState(list,index,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
    ListView_EnsureVisible(list,index,FALSE);
}
static int selected(HWND list) { return ListView_GetNextItem(list,-1,LVNI_SELECTED); }
static void syncKey() {
    int i=selected(keys);
    EnableWindow(item(IDC_KEY),i>=0);
    if (i<0) return;
    for (int k=0;k<SendMessage(item(IDC_KEY),CB_GETCOUNT,0,0);++k)
        if (SendMessage(item(IDC_KEY),CB_GETITEMDATA,k,0)==settings.keys[i]) { select(IDC_KEY,k); break; }
}
static std::wstring keyName(SDL_Scancode code) {
    std::string text=SDL_GetScancodeName(code);
    return {text.begin(),text.end()};
}
static void updateKeys() {
    for (int i=0;i<int(settings.keys.size());++i) {
        auto label=keyName(settings.keys[i]);
        ListView_SetItemText(keys,i,1,label.data());
    }
    syncKey();
}
static void readPacks() {
    settings.packs.clear();
    for (int i=0;i<int(names.size());++i)
        if (ListView_GetCheckState(packs,i)) settings.packs.push_back(names[i]);
}
static void showPacks(int pos=0) {
    updating=true;
    ListView_DeleteAllItems(packs);
    for (int i=0;i<int(names.size());++i) {
        row(packs,i,names[i].c_str());
        bool enabled=std::find(settings.packs.begin(),settings.packs.end(),names[i])!=settings.packs.end();
        ListView_SetCheckState(packs,i,enabled);
    }
    if (!names.empty()) focusRow(packs,pos);
    updating=false;
}
static void refresh() {
    auto root=paths.mods;
    names.clear();
    if (fs::is_directory(root)) {
        for (auto& d:fs::directory_iterator(root))
            if (d.is_directory() && _wcsicmp(d.path().filename().c_str(),L"afs") && fs::is_directory(d.path()/"afs"))
                names.push_back(d.path().filename());
    }
    std::sort(names.begin(),names.end());
    auto rank=[](const auto& p){return std::find(settings.packs.begin(),settings.packs.end(),p);};
    std::stable_sort(names.begin(),names.end(),[&](auto& a,auto& b){return rank(a)<rank(b);});
    showPacks();

}
static void init(HWND window) {
    form=window;
    set_app_icon(form);
    settings=prefs::load(paths.config);
    if (settings.disc.empty()) {
        for (auto dir=app_directory(); ;dir=dir.parent_path()) {
            if (fs::is_regular_file(dir/"disc_extracted/AFSLIST0.AFS")) {
                settings.disc=dir/"disc_extracted";
                break;
            }
            if (dir==dir.root_path()) break;
        }
    }
    SetDlgItemText(form,IDC_DATA,settings.disc.c_str());
    HWND tabs=item(IDC_TABS);
    SetWindowPos(tabs,HWND_BOTTOM,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    for (auto text:{L"  Graphics  ",L"  Controls  ",L"  Mods  "}) {
        TCITEM t{};
        t.mask=TCIF_TEXT;
        t.pszText=const_cast<wchar_t*>(text);
        TabCtrl_InsertItem(tabs,TabCtrl_GetItemCount(tabs),&t);
    }
    for (int h:prefs::heights) {
        add(IDC_RES,std::format(L"{} x {}",h*16/9,h).c_str());
        if (h==settings.height) select(IDC_RES,int(SendMessage(item(IDC_RES),CB_GETCOUNT,0,0))-1);
    }
    for (auto s:{L"Windowed",L"Borderless fullscreen"}) add(IDC_MODE,s);
    select(IDC_MODE,settings.fullscreen);
    for (auto s:{L"Off",L"2x MSAA",L"4x MSAA",L"8x MSAA"}) add(IDC_AA,s);
    select(IDC_AA,std::countr_zero(unsigned(settings.samples)));
    for (auto s:{L"Nearest (original)",L"Bilinear"}) add(IDC_FILTER,s);
    select(IDC_FILTER,settings.linear);
    keys=item(IDC_KEYS);
    packs=item(IDC_PACKS);
    RECT rc{};
    GetClientRect(keys,&rc);
    int width=rc.right-GetSystemMetrics(SM_CXVSCROLL)-2;
    ListView_SetExtendedListViewStyle(keys,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER);
    column(keys,0,L"Action",width*2/3);
    column(keys,1,L"Key",width/3);
    for (int i=0;i<int(settings.keys.size());++i) row(keys,i,prefs::actions[i].label);
    for (int n=SDL_SCANCODE_A;n<=SDL_SCANCODE_RGUI;++n) {
        auto name=keyName(SDL_Scancode(n));
        if (name.empty()) continue;
        int index=int(SendMessage(item(IDC_KEY),CB_ADDSTRING,0,LPARAM(name.c_str())));
        SendMessage(item(IDC_KEY),CB_SETITEMDATA,index,n);
    }
    focusRow(keys,0);
    updateKeys();
    ListView_SetExtendedListViewStyle(packs,LVS_EX_FULLROWSELECT|LVS_EX_CHECKBOXES|LVS_EX_DOUBLEBUFFER);
    column(packs,0,L"Mod packs   /   highest priority first",width);
    CheckDlgButton(form,IDC_LOOSE,settings.loose ? BST_CHECKED : BST_UNCHECKED);
    refresh();
    page();
    SetDlgItemText(form,IDC_STATUS,L"");
}

static void header(const DRAWITEMSTRUCT& draw) {
    auto dc=draw.hDC;
    RECT r=draw.rcItem;
    auto brush=CreateSolidBrush(RGB(16,45,69));
    FillRect(dc,&r,brush);
    DeleteObject(brush);
    int h=r.bottom;
    DrawIconEx(dc,h/4,h/6,LoadIcon(nullptr,IDI_APPLICATION),
               h*2/3,h*2/3,0,nullptr,DI_NORMAL);
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,RGB(245,250,255));
    auto font=CreateFont(-h*2/5,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,0,L"Segoe UI");
    auto old=SelectObject(dc,font);
    r.left=h*11/10;
    DrawText(dc,L"MS Saga",-1,&r,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
    SelectObject(dc,old);
    DeleteObject(font);
    r.right-=h/3;
    SetTextColor(dc,RGB(166,211,236));
    DrawText(dc,L"A   N E W   D A W N",-1,&r,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
}
static INT_PTR CALLBACK dialog(HWND window, UINT msg, WPARAM command, LPARAM param) {
    try {
        if (msg==WM_INITDIALOG) {
            paths=param ? *reinterpret_cast<Paths*>(param) : Paths{prefs::file(),app_directory()/"mods"};
            init(window);
            return TRUE;
        }
        if (msg==WM_CTLCOLORSTATIC) {
            int id=GetDlgCtrlID(HWND(param));
            if (id>=200 && id<500) {
                SetBkMode(HDC(command),TRANSPARENT);
                return INT_PTR(GetStockObject(NULL_BRUSH));
            }
        }
        if (msg==WM_DRAWITEM && command==IDC_HEADER) {
            header(*reinterpret_cast<DRAWITEMSTRUCT*>(param));
            return TRUE;
        }
        if (msg==WM_NOTIFY) {
            auto& n=*reinterpret_cast<NMHDR*>(param);
            if (n.idFrom==IDC_TABS && n.code==TCN_SELCHANGE) page();
            if (n.idFrom==IDC_KEYS && n.code==LVN_ITEMCHANGED) syncKey();
            if (n.idFrom==IDC_PACKS && n.code==LVN_ITEMCHANGED && !updating &&
                ((reinterpret_cast<NMLISTVIEW*>(param)->uOldState^reinterpret_cast<NMLISTVIEW*>(param)->uNewState)&LVIS_STATEIMAGEMASK))
                SetDlgItemText(window,IDC_STATUS,L"Unsaved changes");
            return FALSE;
        }
        if (msg!=WM_COMMAND) return FALSE;
        int id=LOWORD(command);
        if (HIWORD(command)==CBN_SELCHANGE || (id==IDC_DATA && HIWORD(command)==EN_CHANGE)
            || id==IDC_RESET || id==IDC_LOOSE || id==IDC_HIGHER || id==IDC_LOWER)
            SetDlgItemText(window,IDC_STATUS,L"Unsaved changes");
        switch (id) {
        case IDC_KEY:
            if (HIWORD(command)==CBN_SELCHANGE && selected(keys)>=0) {
                settings.bind(selected(keys),SDL_Scancode(SendMessage(item(IDC_KEY),CB_GETITEMDATA,selection(IDC_KEY),0)));
                updateKeys();
            }
            return TRUE;
        case IDC_RESET: settings.keys=prefs::Settings{}.keys; updateKeys(); return TRUE;
        case IDC_REFRESH: readPacks(); refresh(); return TRUE;
        case IDC_HIGHER: case IDC_LOWER: {
            int from=selected(packs), to=from+(id==IDC_HIGHER?-1:1);
            if (from>=0 && to>=0 && to<int(names.size())) {
                readPacks();
                std::swap(names[from],names[to]);
                showPacks(to);
            }
            return TRUE;
        }
        case IDCANCEL: EndDialog(window, 0); return TRUE;
        case IDC_BROWSE: browse(window); return TRUE;
        case IDC_MODS: {
            auto dir = paths.mods;
            fs::create_directories(dir / "afs");
            if (reinterpret_cast<INT_PTR>(ShellExecuteW(window, L"open", dir.c_str(), nullptr, nullptr, SW_SHOW)) <= 32)
                throw std::runtime_error("Cannot open the mods folder");
            return TRUE;
        }
        case IDC_SAVE: case IDOK: {
            std::wstring data(32768, L'\0');
            data.resize(GetDlgItemTextW(window, IDC_DATA, data.data(), static_cast<int>(data.size())));
            auto dir = data.empty() ? fs::path{} : fs::absolute(data);
            if (id==IDOK && (dir.empty() || !fs::is_regular_file(dir / "SLUS_212.70") || !fs::is_regular_file(dir / "AFSLIST0.AFS")))
                throw std::runtime_error("Choose the extracted US disc folder containing SLUS_212.70 and AFSLIST0.AFS.");
            settings.disc=dir;
            settings.height=prefs::heights[selection(IDC_RES)];
            settings.samples=1<<selection(IDC_AA);
            settings.fullscreen=selection(IDC_MODE)==1;
            settings.linear=selection(IDC_FILTER)==1;
            settings.loose=IsDlgButtonChecked(form,IDC_LOOSE)==BST_CHECKED;
            readPacks();
            prefs::save(paths.config,settings);
            SetDlgItemText(form,IDC_STATUS,L"Settings saved");
            if (id==IDC_SAVE) return TRUE;
            auto exe = app_directory() / "MSSagaPC.exe";
            // Append "." so a trailing directory separator cannot escape the closing quote.
            std::wstring cmd = L"\"" + exe.wstring() + L"\" --data \"" + (dir / L".").wstring() + L"\"";
            STARTUPINFOW si{sizeof(si)};
            PROCESS_INFORMATION pi{};
            if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                                nullptr, nullptr, &si, &pi))
                throw std::system_error(GetLastError(), std::system_category(), "Cannot start MSSagaPC");
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            EndDialog(window, 0);
            return TRUE;
        }
        }
    } catch (const std::exception& e) {
        MessageBoxA(window, e.what(), "MS Saga launcher", MB_ICONERROR);
        if (msg==WM_INITDIALOG) EndDialog(window,1);
    }
    return FALSE;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    SetProcessDPIAware();
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_LISTVIEW_CLASSES|ICC_TAB_CLASSES};
    InitCommonControlsEx(&controls);
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    auto result = DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_LAUNCHER), nullptr, dialog, 0);
    CoUninitialize();
    return result == -1 ? 1 : 0;
}
