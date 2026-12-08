#pragma once
#include <shellapi.h>
namespace releases {
static HANDLE check;
static DWORD nextVersion;
static ULONGLONG deadline;
static std::wstring label(DWORD n) {
    return std::format(L"v{}.{}.{}",n/1000000,(n/1000)%1000,n%1000);
}
static bool packaged() {
    return fs::exists(app_directory()/"MSSagaUpdate.exe") && fs::exists(app_directory()/"START-HERE.txt");
}
static HANDLE run(std::wstring args) {
    auto exe=app_directory()/"MSSagaUpdate.exe";
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    auto cmd=L"\""+exe.wstring()+L"\" "+args;
    if(!CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
                       nullptr,app_directory().c_str(),&si,&pi)) return nullptr;
    CloseHandle(pi.hThread);
    return pi.hProcess;
}
static void closeCheck() {
    KillTimer(form,901);
    if(check) CloseHandle(check);
    check=nullptr;
}
static void result(DWORD code) {
    closeCheck();
    if(code>999999999) code=0;
    nextVersion=code>portable::version?code:0;
    auto status=label(portable::version)+L"   /   "+
        (!code?L"Could not check for updates":nextVersion?L"Update available":L"Up to date");
    SetWindowTextW(item(IDC_VERSION),status.c_str());
    SetWindowTextW(item(IDC_UPDATE),nextVersion?(L"Update to "+label(code)).c_str():L"Check for updates");
    EnableWindow(item(IDC_UPDATE),TRUE);
}
static void start(bool automatic) {
    nextVersion=0;
    if(!packaged()) {
        SetWindowTextW(item(IDC_VERSION),(label(portable::version)+L"   /   Local build").c_str());
        SetWindowTextW(item(IDC_UPDATE),L"GitHub releases");
        return;
    }
    if(!automatic || check) return;
    EnableWindow(item(IDC_UPDATE),FALSE);
    SetWindowTextW(item(IDC_VERSION),(label(portable::version)+L"   /   Checking for updates...").c_str());
    check=run(L"--check");
    deadline=GetTickCount64()+20000;
    if(!check || !SetTimer(form,901,200,nullptr)) result(0);
}
static void poll() {
    if(!check) return;
    DWORD code=0;
    if(WaitForSingleObject(check,0)==WAIT_OBJECT_0) GetExitCodeProcess(check,&code);
    else if(GetTickCount64()<deadline) return;
    result(code);
}
static void click() {
    if(!packaged()) {
        ShellExecuteW(form,L"open",L"https://github.com/Spamroach/MSSagaNative/releases/latest",nullptr,nullptr,SW_SHOWNORMAL);
    } else if(!nextVersion) start(true);
    else if(MessageBoxW(form,L"Close the game and any other launchers first. Unsaved settings will be lost.\n\nDownload the update from GitHub and restart the launcher?",
                        L"Update MS Saga Native",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)==IDYES) {
        auto process=run(L"--install "+std::to_wstring(nextVersion));
        if(!process) throw std::runtime_error("Cannot start updater. Download the ZIP from GitHub Releases.");
        CloseHandle(process);
        EndDialog(form,0);
    }
}
}
