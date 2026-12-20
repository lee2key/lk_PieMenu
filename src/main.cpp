#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <dwmapi.h>
#include <objidl.h>
#include <gdiplus.h>
#include <string>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cwctype>
#include <cstdio>

using std::wstring;
constexpr double PI = 3.141592653589793;
constexpr UINT TRAY = WM_APP + 1, OPEN_SETTINGS = WM_APP + 2, RUN_ACTION = WM_APP + 3;
constexpr ULONG_PTR INPUT_TAG = 0x5049454D;
constexpr int MOUSE_BACK = 0x201, MOUSE_FORWARD = 0x202;
constexpr int UI_CORNER_RADIUS=4;
constexpr wchar_t UI_FONT_FACE[]=L"Roboto Flex";
// Register the embedded font privately for this process, including self-tests.
struct EmbeddedFont {
    HANDLE handle=nullptr;
    bool Load(HINSTANCE module) {
        HRSRC resource=FindResourceW(module,MAKEINTRESOURCEW(102),MAKEINTRESOURCEW(10));
        if(!resource) return false;
        HGLOBAL data=LoadResource(module,resource);
        DWORD count=0;
        if(data) handle=AddFontMemResourceEx(LockResource(data),SizeofResource(module,resource),nullptr,&count);
        return handle&&count>0;
    }
    ~EmbeddedFont() { if(handle) RemoveFontMemResourceEx(handle); }
};
bool IsMouseTrigger(int trigger) { return trigger==MOUSE_BACK||trigger==MOUSE_FORWARD; }
bool ValidTrigger(int trigger) { return (trigger>0&&trigger<=0x1ff)||IsMouseTrigger(trigger); }
struct Action { wstring label; int kind = 0; wstring value; }; // 0: empty, 1: shortcut, 2: text, 3: file, 4: app, 5: URL
struct Profile { wstring name, exe, title; bool excluded = false; bool global = false; Action actions[8]; };
struct Settings {
    int delay = 150, radius = 170, dead = 36, font = 14, trigger = MOUSE_BACK;
    COLORREF bg = RGB(29,32,39), fg = RGB(237,239,244), accent = RGB(69,111,220);
    std::vector<Profile> profiles;
} config;
constexpr int MAX_MENUS=6, TAB_HEIGHT=40;
// The editor keeps the selected menu in config. Other slots hold their own settings.
std::vector<Settings> menus(1);
int editMenu=0, activeMenu=0, heldTrigger=-1;
const Settings& MenuAt(int index) { return index==editMenu?config:menus[index]; }
int FindMenu(int trigger) {
    if(!ValidTrigger(trigger)) return -1;
    for(int i=0;i<(int)menus.size();++i) if(MenuAt(i).trigger==trigger) return i;
    return -1;
}
HINSTANCE instance;
HWND mainWindow, overlay, profilesBox, nameEdit, exeEdit, titleEdit, excludedBox;
HWND labelEdit, kindBox, valueEdit, delayEdit, radiusEdit, deadEdit, fontEdit, autoBox, preview;
HWND triggerButton, addMenuButton;
HWND menuTabs[MAX_MENUS]{};
void RefreshMenuTabs();
HWND itemHint1,itemHint2;
bool recording = false;
bool tapShift = false;
int captureRelease = -1;
HFONT uiFont;
HBRUSH darkBrush;
HBRUSH panelBrush,fieldBrush,dropdownBrush;
constexpr COLORREF UI_ROOT=RGB(46,46,46), UI_PANEL=RGB(59,59,59), UI_FIELD=RGB(84,84,84), UI_DROPDOWN=RGB(40,40,40), UI_TEXT=RGB(224,224,224), UI_BLUE=RGB(71,114,179);
std::vector<HWND> editorPanels;
HHOOK hook, mouseHook;
NOTIFYICONDATAW tray{};
wstring configPath;
bool loading = false, paused = false, held = false, visible = false, cancelled = false, dirty = false;
HWND target;
POINT center, originalCursor;
int activeProfile = -1, selected = -1, editProfile = 0, editSector = 0, overlayRadius = 170, overlayDead = 36, overlayDpi = 96;
Action pendingAction;
UINT taskbarCreated;
HICON appIcon;
ULONG_PTR graphicsToken;

struct Card { wstring label; double x=0,y=0,width=0,height=0; };
struct CardLayout { std::vector<Card> cards; double half=0, dead=0, compact=1; int font=0; };
CardLayout LayoutCards(const Profile* profile,const Settings& settings=config) {
    CardLayout layout; layout.font=MulDiv(settings.font,96,72);
    HDC dc=GetDC(nullptr);
    HFONT font=CreateFontW(-layout.font,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,UI_FONT_FACE);
    auto old=SelectObject(dc,font); TEXTMETRICW tm{}; GetTextMetricsW(dc,&tm);
    double height=tm.tmHeight+layout.font*1.2;
    for(int i=0;i<(profile?8:1);i++) {
        wstring label=profile?profile->actions[i].label:L"Empty"; if(label.empty()) label=L"Empty";
        SIZE size{}; GetTextExtentPoint32W(dc,label.c_str(),(int)label.size(),&size);
        double width=std::max((double)size.cx+layout.font*1.45,54.0);
        layout.cards.push_back({label,0,0,width,height});
    }
    SelectObject(dc,old); DeleteObject(font); ReleaseDC(nullptr,dc);
    // Radius changes card positions only. Font size controls the card dimensions.
    double compact=1,orbit=settings.radius;
    layout.compact=compact;
    layout.dead=std::min((double)settings.dead,std::max(1.0,orbit-8));
    for(size_t i=0;i<layout.cards.size();i++) {
        auto& card=layout.cards[i]; double a=(double)i*PI/4-PI/2;
        card.width*=compact; card.height*=compact;
        card.x=orbit*std::cos(a); card.y=orbit*std::sin(a);
        // Visual adjustment only: bring diagonal cards toward the horizontal centerline.
        if(i%2==1) card.y*=0.8;
        layout.half=std::max({layout.half,std::abs(card.x)+card.width/2+5,std::abs(card.y)+card.height/2+5});
    }
    layout.half=std::max(layout.half,layout.dead+10*compact); return layout;
}
double LayoutScale(const CardLayout& layout,const RECT& rect) {
    return std::max(1L,std::min(rect.right-rect.left,rect.bottom-rect.top))/(2*layout.half);
}

wstring Lower(const wstring& s) {
    if(s.empty()) return s;
    int count=LCMapStringEx(LOCALE_NAME_INVARIANT,LCMAP_LOWERCASE,s.data(),(int)s.size(),nullptr,0,nullptr,nullptr,0);
    if(!count) return s;
    wstring result(count,L'\0');
    if(!LCMapStringEx(LOCALE_NAME_INVARIANT,LCMAP_LOWERCASE,s.data(),(int)s.size(),result.data(),count,nullptr,nullptr,0)) return s;
    return result;
}
wstring Trim(wstring s) {
    auto first = s.find_first_not_of(L" \r\n\t");
    if(first == wstring::npos) return L"";
    return s.substr(first, s.find_last_not_of(L" \r\n\t") - first + 1);
}
wstring Text(HWND h) { int n=GetWindowTextLengthW(h); wstring s(n+1, L'\0'); GetWindowTextW(h,s.data(),n+1); s.resize(n); return s; }
void SetText(HWND h, const wstring& s) { SetWindowTextW(h,s.c_str()); }
wstring ExePath() { wchar_t b[32768]; GetModuleFileNameW(nullptr,b,32768); return b; }
int Number(HWND h, int lo, int hi, int fallback) {
    try { return std::clamp(std::stoi(Text(h)),lo,hi); } catch(...) { return fallback; }
}
wstring Read(const wstring& path, const wstring& section, const wchar_t* key, const wstring& fallback=L"") {
    wchar_t b[8192]; GetPrivateProfileStringW(section.c_str(),key,fallback.c_str(),b,8192,path.c_str()); return b;
}
int ReadInt(const wstring& path, const wstring& section, const wchar_t* key, int fallback, int lo, int hi) {
    try { return std::clamp(std::stoi(Read(path,section,key)),lo,hi); } catch(...) { return fallback; }
}
void EnsureGlobal(Settings& s) {
    for(auto& p:s.profiles) if(p.global) { p.name=L"Global"; p.exe.clear(); p.title.clear(); return; }
    Profile p; p.name=L"Global"; p.global=true; s.profiles.push_back(p);
}
void Defaults() {
    config=Settings{};
    config.delay=100;
    config.radius=120;
    config.trigger=MOUSE_BACK;
    config.dead=36;
    config.font=14;
    config.bg=2564125;
    config.fg=16052205;
    config.accent=14446405;
    { Profile p;
      p.name=L"Global";
      p.exe=L"";
      p.title=L"";
      p.global=true; p.excluded=false;
      p.actions[0]={L"Explorer",4,L"explorer.exe"};
      p.actions[1]={L"Figma",4,L"C:\\Users\\lee2key\\AppData\\Local\\Figma\\app-126.10.13\\Figma.exe"};
      p.actions[2]={L"Telegram",4,L"C:\\Users\\lee2key\\AppData\\Roaming\\Telegram Desktop\\Telegram.exe"};
      p.actions[3]={L"Blender",4,L"C:\\Program Files\\Blender Foundation\\Blender 5.2\\blender-launcher.exe"};
      p.actions[4]={L"Houdini",4,L"C:\\Program Files\\Side Effects Software\\Houdini 22.0.368\\bin\\houdini.exe"};
      p.actions[5]={L"VPN",4,L"C:\\Program Files\\AmneziaVPN\\AmneziaVPN.exe"};
      p.actions[6]={L"Browser",4,L"C:\\Users\\lee2key\\AppData\\Local\\Vivaldi\\Application\\vivaldi.exe"};
      p.actions[7]={L"After",4,L"C:\\Program Files\\Adobe\\Adobe After Effects 2025\\Support Files\\AfterFX.exe"};
      config.profiles.push_back(p); }
    EnsureGlobal(config);
}
wstring EnglishDefault(const wstring& label) {
    static const std::pair<const wchar_t*,const wchar_t*> names[]={
        {L"\u041f\u0443\u0441\u0442\u043e",L"Empty"},
        {L"\u041f\u0440\u043e\u0432\u043e\u0434\u043d\u0438\u043a",L"File Explorer"},
        {L"\u0421\u043e\u0437\u0434\u0430\u0442\u044c \u043f\u0430\u043f\u043a\u0443",L"New Folder"},
        {L"\u041a\u043e\u043f\u0438\u0440\u043e\u0432\u0430\u0442\u044c",L"Copy"},
        {L"\u0412\u0441\u0442\u0430\u0432\u0438\u0442\u044c",L"Paste"},
        {L"\u041f\u0435\u0440\u0435\u0438\u043c\u0435\u043d\u043e\u0432\u0430\u0442\u044c",L"Rename"},
        {L"\u0423\u0434\u0430\u043b\u0438\u0442\u044c",L"Delete"},
        {L"\u0421\u0432\u043e\u0439\u0441\u0442\u0432\u0430",L"Properties"},
        {L"\u0412\u044b\u0440\u0435\u0437\u0430\u0442\u044c",L"Cut"},
        {L"\u0412\u0432\u0435\u0440\u0445",L"Up"},
        {L"\u041d\u043e\u0432\u044b\u0439 \u0444\u0430\u0439\u043b",L"New File"},
        {L"\u041e\u0442\u043a\u0440\u044b\u0442\u044c",L"Open"},
        {L"\u0421\u043e\u0445\u0440\u0430\u043d\u0438\u0442\u044c",L"Save"},
        {L"\u0421\u043e\u0445\u0440\u0430\u043d\u0438\u0442\u044c \u043a\u0430\u043a",L"Save As"},
        {L"\u041f\u043e\u0438\u0441\u043a / \u0438\u043c\u043f\u043e\u0440\u0442",L"Search / import"},
        {L"\u041e\u0442\u043c\u0435\u043d\u0438\u0442\u044c",L"Undo"},
        {L"\u041f\u043e\u0432\u0442\u043e\u0440\u0438\u0442\u044c",L"Redo"},
        {L"\u041f\u0440\u0438\u043b\u043e\u0436\u0435\u043d\u0438\u0435",L"Application"},
        {L"\u041d\u043e\u0432\u043e\u0435 \u043f\u0440\u0438\u043b\u043e\u0436\u0435\u043d\u0438\u0435",L"New Application"}
    };
    for(const auto& name:names) if(label==name.first) return name.second;
    return label;
}
Settings Load(const wstring& path,int menu=0) {
    wstring prefix=menu?L"Menu"+std::to_wstring(menu)+L".":L"";
    wstring general=prefix+L"General";
    Settings s;
    s.delay=ReadInt(path,general,L"Delay",150,50,1500);
    s.radius=ReadInt(path,general,L"Radius",170,60,400);
    s.dead=ReadInt(path,general,L"DeadZone",36,15,90);
    s.font=ReadInt(path,general,L"Font",14,9,28);
    s.trigger=ReadInt(path,general,L"Trigger",menu?0:MOUSE_BACK,0,MOUSE_FORWARD);
    if(s.trigger!=0&&!ValidTrigger(s.trigger)) s.trigger=menu?0:MOUSE_BACK;
    if(menu==0&&s.trigger==0&&ReadInt(path,L"General",L"Menus",0,0,MAX_MENUS)==0) s.trigger=MOUSE_BACK;
    s.bg=(COLORREF)ReadInt(path,general,L"Background",(int)s.bg,0,0xffffff);
    s.fg=(COLORREF)ReadInt(path,general,L"Foreground",(int)s.fg,0,0xffffff);
    s.accent=(COLORREF)ReadInt(path,general,L"Accent",(int)s.accent,0,0xffffff);
    int n=ReadInt(path,general,L"Profiles",0,0,101);
    for(int i=0;i<n;i++) {
        wstring sec=prefix+L"Profile"+std::to_wstring(i); Profile p;
        p.name=EnglishDefault(Read(path,sec,L"Name",L"Application")); p.exe=Read(path,sec,L"Exe"); p.title=Read(path,sec,L"Title");
        p.excluded=ReadInt(path,sec,L"Excluded",0,0,1)!=0;
        p.global=ReadInt(path,sec,L"Global",0,0,1)!=0;
        for(int j=0;j<8;j++) {
            wstring a=sec+L".Action"+std::to_wstring(j);
            p.actions[j]={EnglishDefault(Read(path,a,L"Label")),ReadInt(path,a,L"Kind",0,0,5),Read(path,a,L"Value")};
            if(p.actions[j].kind==3&&ReadInt(path,general,L"ActionTypes",1,1,2)==1) {
                auto value=Lower(p.actions[j].value);
                if(value.find(L"://")!=wstring::npos||value.find(L"mailto:")==0) p.actions[j].kind=5;
                else if(value.size()>=4&&value.substr(value.size()-4)==L".exe") p.actions[j].kind=4;
            }
        }
        s.profiles.push_back(p);
    }
    EnsureGlobal(s);
    return s;
}
void LoadMenus(const wstring& path) {
    editMenu=0;
    config=Load(path);
    int count=ReadInt(path,L"General",L"Menus",1,1,MAX_MENUS);
    menus.assign(1,Settings{});
    for(int i=1;i<count;++i) {
        Settings next=Load(path,i);
        if(FindMenu(next.trigger)>=0) next.trigger=0;
        menus.push_back(std::move(next));
    }
}
bool Save(const wstring& path) {
    // Build a complete UTF-16 INI beside the destination, then replace it atomically.
    wstring content;
    auto clean=[](wstring s) { for(auto& c:s) if(c==L'\r'||c==L'\n') c=L' '; return s; };
    auto put=[&](const wstring& k,const wstring& v) { content+=k+L"="+clean(v)+L"\r\n"; };
    for(int menu=0;menu<(int)menus.size();++menu) {
        const auto& settings=MenuAt(menu);
        wstring prefix=menu?L"Menu"+std::to_wstring(menu)+L".":L"";
        content+=L"["+prefix+L"General]\r\n";
        if(menu==0) put(L"Menus",std::to_wstring(menus.size()));
        put(L"ActionTypes",L"2"); put(L"Version",L"1"); put(L"Delay",std::to_wstring(settings.delay)); put(L"Radius",std::to_wstring(settings.radius)); put(L"Trigger",std::to_wstring(settings.trigger));
        put(L"DeadZone",std::to_wstring(settings.dead)); put(L"Font",std::to_wstring(settings.font));
        put(L"Background",std::to_wstring(settings.bg)); put(L"Foreground",std::to_wstring(settings.fg)); put(L"Accent",std::to_wstring(settings.accent));
        put(L"Profiles",std::to_wstring(settings.profiles.size()));
        for(size_t i=0;i<settings.profiles.size();i++) {
            auto& p=settings.profiles[i]; wstring sec=prefix+L"Profile"+std::to_wstring(i);
            content+=L"\r\n["+sec+L"]\r\n";
            put(L"Global",p.global?L"1":L"0"); put(L"Name",p.name); put(L"Exe",p.exe); put(L"Title",p.title); put(L"Excluded",p.excluded?L"1":L"0");
            for(int j=0;j<8;j++) {
                content+=L"\r\n["+sec+L".Action"+std::to_wstring(j)+L"]\r\n";
                put(L"Label",p.actions[j].label); put(L"Kind",std::to_wstring(p.actions[j].kind)); put(L"Value",p.actions[j].value);
            }
        }
    }
    wstring tmp=path+L".tmp";
    HANDLE f=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE) return false;
    DWORD written=0; const wchar_t bom=0xfeff;
    bool ok=WriteFile(f,&bom,2,&written,nullptr)&&written==2;
    DWORD bytes=(DWORD)(content.size()*sizeof(wchar_t));
    ok=ok&&WriteFile(f,content.data(),bytes,&written,nullptr)&&written==bytes;
    ok=ok&&FlushFileBuffers(f); CloseHandle(f);
    if(ok) ok=MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
    if(!ok) DeleteFileW(tmp.c_str());
    return ok;
}
bool Matches(const Profile& p,const wstring& exe,const wstring& title) {
    if(p.exe.empty()&&p.title.empty()) return false;
    return (p.exe.empty()||Lower(p.exe)==Lower(exe))&&(p.title.empty()||Lower(title).find(Lower(p.title))!=wstring::npos);
}
int Match(const wstring& exe,const wstring& title,const Settings& settings=config) {
    // Exclusions always win; specific title rules precede process-only rules.
    int result=-1, score=-1, fallback=-1;
    for(size_t i=0;i<settings.profiles.size();i++) {
        const auto& p=settings.profiles[i]; if(p.global) { fallback=p.excluded?-2:(int)i; continue; } if(!Matches(p,exe,title)) continue;
        if(p.excluded) return -2;
        int s=(!p.exe.empty()?1:0)+(!p.title.empty()?2:0);
        if(s>score) { result=(int)i; score=s; }
    }
    return result>=0?result:fallback;
}
int Sector(double x,double y,double dead) {
    if(x*x+y*y<=dead*dead) return -1;
    double a=std::atan2(x,-y)+PI/8;
    if(a<0) a+=2*PI;
    return ((int)(a/(PI/4)))%8;
}
bool Shortcut(const wstring& value,std::vector<WORD>& keys) {
    keys.clear(); size_t pos=0;
    while(pos<value.size()) {
        size_t end=value.find(L'+',pos); if(end==wstring::npos) end=value.size();
        wstring t=Lower(Trim(value.substr(pos,end-pos))); WORD key=0;
        if(t==L"ctrl"||t==L"control") key=VK_CONTROL;
        else if(t==L"shift") key=VK_SHIFT;
        else if(t==L"alt") key=VK_MENU;
        else if(t==L"win") key=VK_LWIN;
        else if(t==L"enter") key=VK_RETURN;
        else if(t==L"delete"||t==L"del") key=VK_DELETE;
        else if(t==L"backspace") key=VK_BACK;
        else if(t==L"escape"||t==L"esc") key=VK_ESCAPE;
        else if(t==L"tab") key=VK_TAB;
        else if(t==L"space") key=VK_SPACE;
        else if(t==L"up") key=VK_UP; else if(t==L"down") key=VK_DOWN;
        else if(t==L"left") key=VK_LEFT; else if(t==L"right") key=VK_RIGHT;
        else if(t==L"home") key=VK_HOME; else if(t==L"end") key=VK_END;
        else if(t==L"pageup") key=VK_PRIOR; else if(t==L"pagedown") key=VK_NEXT;
        else if(t==L"insert") key=VK_INSERT;
        else if(t.size()==1&&((t[0]>=L'a'&&t[0]<=L'z')||(t[0]>=L'0'&&t[0]<=L'9'))) key=(WORD)towupper(t[0]);
        else if(t.size()>=2&&t[0]==L'f') {
            try { size_t used=0; int n=std::stoi(t.substr(1),&used); if(used!=t.size()-1||n<1||n>24) return false; key=(WORD)(VK_F1+n-1); } catch(...) { return false; }
        }
        if(!key) return false;
        keys.push_back(key); pos=end+1;
        if(end+1==value.size()) return false;
    }
    if(keys.empty()) return false;
    for(size_t i=0;i+1<keys.size();i++) if(keys[i]!=VK_CONTROL&&keys[i]!=VK_SHIFT&&keys[i]!=VK_MENU&&keys[i]!=VK_LWIN) return false;
    WORD last=keys.back(); return last!=VK_CONTROL&&last!=VK_SHIFT&&last!=VK_MENU&&last!=VK_LWIN;
}
INPUT Key(WORD key,bool up=false,bool scan=false) {
    INPUT i{}; i.type=INPUT_KEYBOARD; i.ki.dwExtraInfo=INPUT_TAG;
    if(scan) { i.ki.wScan=key&0xff; i.ki.dwFlags=KEYEVENTF_SCANCODE|((key&0x100)?KEYEVENTF_EXTENDEDKEY:0); }
    else { i.ki.wVk=key; if(key==VK_DELETE||key==VK_INSERT||key==VK_HOME||key==VK_END||key==VK_PRIOR||key==VK_NEXT||key==VK_UP||key==VK_DOWN||key==VK_LEFT||key==VK_RIGHT||key==VK_LWIN||key==VK_RWIN||key==VK_RCONTROL||key==VK_RMENU) i.ki.dwFlags=KEYEVENTF_EXTENDEDKEY; }
    if(up) i.ki.dwFlags|=KEYEVENTF_KEYUP; return i;
}
void Balloon(const wchar_t* message) {
    tray.uFlags=NIF_INFO; wcscpy_s(tray.szInfoTitle,L"PieMenu"); wcsncpy_s(tray.szInfo,message,_TRUNCATE);
    tray.dwInfoFlags=NIIF_INFO; Shell_NotifyIconW(NIM_MODIFY,&tray);
}
void Execute(const Action& a) {
    if(a.kind==0||a.value.empty()) return;
    if(GetForegroundWindow()!=target||!IsWindow(target)) return;
    if(a.kind>=3&&a.kind<=5) {
        auto result=ShellExecuteW(nullptr,L"open",a.value.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
        if((INT_PTR)result<=32) Balloon(L"Could not open the file or application.");
        return;
    }
    std::vector<INPUT> inputs;
    if(a.kind==1) {
        std::vector<WORD> keys; if(!Shortcut(a.value,keys)) { Balloon(L"Invalid keyboard shortcut."); return; }
        // Temporarily release physical modifiers, then restore their held state.
        std::vector<WORD> physical;
        for(WORD k : {VK_LCONTROL,VK_RCONTROL,VK_LSHIFT,VK_RSHIFT,VK_LMENU,VK_RMENU,VK_LWIN,VK_RWIN})
            if(GetAsyncKeyState(k)&0x8000) { physical.push_back(k); inputs.push_back(Key(k,true)); }
        for(WORD k:keys) inputs.push_back(Key(k));
        for(auto it=keys.rbegin();it!=keys.rend();++it) inputs.push_back(Key(*it,true));
        for(WORD k:physical) inputs.push_back(Key(k));
    } else if(a.kind==2) {
        for(wchar_t c:a.value) {
            INPUT i{}; i.type=INPUT_KEYBOARD; i.ki.wScan=c; i.ki.dwFlags=KEYEVENTF_UNICODE; i.ki.dwExtraInfo=INPUT_TAG;
            inputs.push_back(i); i.ki.dwFlags|=KEYEVENTF_KEYUP; inputs.push_back(i);
        }
    }
    if(!inputs.empty()&&SendInput((UINT)inputs.size(),inputs.data(),sizeof(INPUT))!=inputs.size())
        Balloon(L"Windows blocked the command. Restart PieMenu as administrator to control an elevated application.");
}
void HidePie() { visible=false; selected=-1; ShowWindow(overlay,SW_HIDE); KillTimer(mainWindow,2); }
void ShowPie() {
    if(cancelled||GetForegroundWindow()!=target) { cancelled=true; return; }
    MONITORINFO mi{sizeof(mi)}; GetMonitorInfoW(MonitorFromPoint(originalCursor,MONITOR_DEFAULTTONEAREST),&mi);
    SetWindowPos(overlay,HWND_TOPMOST,originalCursor.x,originalCursor.y,1,1,SWP_NOACTIVATE|SWP_NOREDRAW);
    overlayDpi=(int)GetDpiForWindow(overlay);
    int maxRadius=std::max(40,(int)std::min(mi.rcWork.right-mi.rcWork.left,mi.rcWork.bottom-mi.rcWork.top)/2-2);
    const auto& settings=MenuAt(activeMenu);
    auto layout=LayoutCards(activeProfile>=0?&settings.profiles[activeProfile]:nullptr,settings);
    overlayRadius=std::min((int)std::ceil(layout.half*overlayDpi/96.0),maxRadius);
    overlayDead=(int)std::lround(layout.dead*overlayRadius/layout.half);
    center.x=std::clamp(originalCursor.x,mi.rcWork.left+overlayRadius,mi.rcWork.right-overlayRadius);
    center.y=std::clamp(originalCursor.y,mi.rcWork.top+overlayRadius,mi.rcWork.bottom-overlayRadius);
    if(center.x!=originalCursor.x||center.y!=originalCursor.y) SetCursorPos(center.x,center.y);
    selected=-1; visible=true;
    SetWindowPos(overlay,HWND_TOPMOST,center.x-overlayRadius,center.y-overlayRadius,overlayRadius*2,overlayRadius*2,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    InvalidateRect(overlay,nullptr,FALSE); SetTimer(mainWindow,2,16,nullptr);
}
wstring TriggerName(int trigger) {
    if(trigger==0) return L"Unassigned";
    if(trigger==MOUSE_BACK) return L"Mouse 4 (Back)";
    if(trigger==MOUSE_FORWARD) return L"Mouse 5 (Forward)";
    if(trigger==0x29) return L"Backtick (~)";
    static HKL english=LoadKeyboardLayoutW(L"00000409",0);
    UINT scan=(trigger&0xff)|((trigger&0x100)?0xe000:0);
    UINT vk=MapVirtualKeyExW(scan,MAPVK_VSC_TO_VK_EX,english);
    if((vk>='A'&&vk<='Z')||(vk>='0'&&vk<='9')) return wstring(1,(wchar_t)vk);
    if(vk>=VK_F1&&vk<=VK_F24) return L"F"+std::to_wstring(vk-VK_F1+1);
    switch(vk) {
        case VK_SPACE:return L"Space";case VK_TAB:return L"Tab";case VK_RETURN:return L"Enter";
        case VK_BACK:return L"Backspace";case VK_DELETE:return L"Delete";case VK_INSERT:return L"Insert";
        case VK_HOME:return L"Home";case VK_END:return L"End";case VK_PRIOR:return L"Page Up";case VK_NEXT:return L"Page Down";
        case VK_UP:return L"Up";case VK_DOWN:return L"Down";case VK_LEFT:return L"Left";case VK_RIGHT:return L"Right";
        case VK_CAPITAL:return L"Caps Lock";case VK_NUMLOCK:return L"Num Lock";case VK_SCROLL:return L"Scroll Lock";
    }
    return L"Scan code "+std::to_wstring(trigger);
}
void UpdateTriggerLabel() {
    SetText(triggerButton,recording?L"Press a key or side button...":TriggerName(config.trigger));
}
INPUT MouseButton(int trigger,bool up=false) {
    INPUT i{}; i.type=INPUT_MOUSE; i.mi.dwFlags=up?MOUSEEVENTF_XUP:MOUSEEVENTF_XDOWN;
    i.mi.mouseData=trigger==MOUSE_BACK?XBUTTON1:XBUTTON2; i.mi.dwExtraInfo=INPUT_TAG; return i;
}
void ReplayTap() {
    if(IsMouseTrigger(heldTrigger)) { INPUT tap[]={MouseButton(heldTrigger),MouseButton(heldTrigger,true)}; SendInput(2,tap,sizeof(INPUT)); return; }
    std::vector<INPUT> inputs; std::vector<WORD> shifts;
    for(WORD key:{VK_LSHIFT,VK_RSHIFT}) if(GetAsyncKeyState(key)&0x8000) shifts.push_back(key);
    if(tapShift&&shifts.empty()) inputs.push_back(Key(VK_LSHIFT));
    if(!tapShift) for(WORD key:shifts) inputs.push_back(Key(key,true));
    inputs.push_back(Key((WORD)heldTrigger,false,true)); inputs.push_back(Key((WORD)heldTrigger,true,true));
    if(tapShift&&shifts.empty()) inputs.push_back(Key(VK_LSHIFT,true));
    if(!tapShift) for(WORD key:shifts) inputs.push_back(Key(key));
    SendInput((UINT)inputs.size(),inputs.data(),sizeof(INPUT));
}
bool BeginHold(int menu,int trigger) {
    if(paused||IsWindowVisible(mainWindow)||(GetAsyncKeyState(VK_CONTROL)&0x8000)||(GetAsyncKeyState(VK_MENU)&0x8000)||(GetAsyncKeyState(VK_LWIN)&0x8000)||(GetAsyncKeyState(VK_RWIN)&0x8000)) return false;
    target=GetForegroundWindow();
    DWORD pid=0; GetWindowThreadProcessId(target,&pid); wchar_t path[32768]{}; DWORD length=32768;
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!process) return false;
    bool queried=QueryFullProcessImageNameW(process,0,path,&length)!=0; CloseHandle(process); if(!queried) return false;
    wstring exe=path; auto slash=exe.find_last_of(L"\\/"); if(slash!=wstring::npos) exe=exe.substr(slash+1);
    wchar_t title[2048]; GetWindowTextW(target,title,2048); const auto& settings=MenuAt(menu); activeProfile=Match(exe,title,settings); if(activeProfile==-2) return false;
    activeMenu=menu; heldTrigger=trigger; held=true; cancelled=false; tapShift=(GetAsyncKeyState(VK_SHIFT)&0x8000)!=0; GetCursorPos(&originalCursor); SetTimer(mainWindow,1,settings.delay,nullptr); return true;
}
void EndHold() {
    KillTimer(mainWindow,1); held=false;
    if(visible) {
        POINT p; GetCursorPos(&p); int s=Sector(p.x-center.x,p.y-center.y,overlayDead); HidePie();
        if(!cancelled&&s>=0&&activeProfile>=0) { pendingAction=MenuAt(activeMenu).profiles[activeProfile].actions[s]; PostMessageW(mainWindow,RUN_ACTION,0,0); }
    } else if(!cancelled&&GetForegroundWindow()==target) ReplayTap();
}
void RecordTrigger(int code,bool assign) {
    recording=false;
    captureRelease=code;
    int existing=FindMenu(code);
    if(assign&&ValidTrigger(code)) {
        if(existing<0||existing==editMenu) { config.trigger=code; dirty=true; }
        else Balloon(L"That activation button is already assigned to another tab.");
    }
    UpdateTriggerLabel();
    RefreshMenuTabs();
}
bool HandleTrigger(int code,bool down) {
    if(held&&code==heldTrigger) {
        if(!down) EndHold();
        return true;
    }
    if(!held&&down) {
        int menu=FindMenu(code);
        if(menu>=0) return BeginHold(menu,code);
    }
    return false;
}
LRESULT CALLBACK Keyboard(int code,WPARAM message,LPARAM data) {
    if(code<0) return CallNextHookEx(hook,code,message,data);
    const auto& k=*(KBDLLHOOKSTRUCT*)data;
    if(k.flags&LLKHF_INJECTED) return CallNextHookEx(hook,code,message,data);
    bool down=message==WM_KEYDOWN||message==WM_SYSKEYDOWN;
    int physicalCode=(int)k.scanCode|((k.flags&LLKHF_EXTENDED)?0x100:0);
    if(physicalCode==captureRelease) { if(!down) captureRelease=-1; return 1; }
    if(recording&&down) {
        if(k.vkCode==VK_LSHIFT||k.vkCode==VK_RSHIFT||k.vkCode==VK_LCONTROL||k.vkCode==VK_RCONTROL||k.vkCode==VK_LMENU||k.vkCode==VK_RMENU||k.vkCode==VK_LWIN||k.vkCode==VK_RWIN) return CallNextHookEx(hook,code,message,data);
        RecordTrigger(physicalCode,k.vkCode!=VK_ESCAPE&&k.scanCode!=0);
        return 1;
    }
    if(HandleTrigger(physicalCode,down)) return 1;
    if(held&&down) {
        // Preserve normal typing order when another key follows a short tap.
        if(!visible&&!cancelled&&k.vkCode!=VK_ESCAPE&&GetForegroundWindow()==target) {
            ReplayTap();
        }
        cancelled=true; KillTimer(mainWindow,1); if(visible) HidePie();
    }
    return CallNextHookEx(hook,code,message,data);
}
int SideButtonCode(WPARAM message,DWORD data) {
    if(message!=WM_XBUTTONDOWN&&message!=WM_XBUTTONUP) return -1;
    WORD button=HIWORD(data); return button==XBUTTON1?MOUSE_BACK:button==XBUTTON2?MOUSE_FORWARD:-1;
}
LRESULT CALLBACK Mouse(int code,WPARAM message,LPARAM data) {
    if(code<0) return CallNextHookEx(mouseHook,code,message,data);
    const auto& m=*(MSLLHOOKSTRUCT*)data;
    if(m.dwExtraInfo==INPUT_TAG) return CallNextHookEx(mouseHook,code,message,data);
    int button=SideButtonCode(message,m.mouseData); if(button<0) return CallNextHookEx(mouseHook,code,message,data);
    bool down=message==WM_XBUTTONDOWN;
    if(button==captureRelease) { if(!down) captureRelease=-1; return 1; }
    if(recording&&down) { RecordTrigger(button,true); return 1; }
    if(HandleTrigger(button,down)) return 1;
    return CallNextHookEx(mouseHook,code,message,data);
}
void RoundedCard(Gdiplus::GraphicsPath& path,float x,float y,float w,float h,float radius) {
    float d=radius*2;
    path.AddArc(x,y,d,d,180.0f,90.0f); path.AddArc(x+w-d,y,d,d,270.0f,90.0f);
    path.AddArc(x+w-d,y+h-d,d,d,0.0f,90.0f); path.AddArc(x,y+h-d,d,d,90.0f,90.0f); path.CloseFigure();
}
void PaintPie(HDC dc,RECT rect,int chosen,const Profile* profile,bool isPreview=false,const Settings& settings=config) {
    const auto layout=LayoutCards(profile,settings); double scale=LayoutScale(layout,rect);
    double cx=(rect.left+rect.right)/2.0,cy=(rect.top+rect.bottom)/2.0;
    auto color=[](COLORREF c) { return Gdiplus::Color(255,GetRValue(c),GetGValue(c),GetBValue(c)); };
    {
        Gdiplus::Graphics g(dc); g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        for(size_t i=0;i<layout.cards.size();i++) {
            const auto& c=layout.cards[i]; float x=(float)(cx+(c.x-c.width/2)*scale),y=(float)(cy+(c.y-c.height/2)*scale);
            float w=(float)(c.width*scale),h=(float)(c.height*scale),corner=(float)(std::min(16.0,c.height*.34)*scale);
            Gdiplus::GraphicsPath path; RoundedCard(path,x,y,w,h,corner);
            COLORREF fill=settings.bg;
            if((int)i==chosen&&profile) fill=RGB((GetRValue(settings.bg)*4+GetRValue(settings.accent))/5,(GetGValue(settings.bg)*4+GetGValue(settings.accent))/5,(GetBValue(settings.bg)*4+GetBValue(settings.accent))/5);
            Gdiplus::SolidBrush brush(color(fill)); g.FillPath(&brush,&path);
            if((int)i==chosen&&profile) { Gdiplus::Pen border(color(settings.accent),(float)std::max(1.0,2*scale)); g.DrawPath(&border,&path); }
        }
        float radius=(float)(layout.dead*scale);
        Gdiplus::Pen track(Gdiplus::Color(255,72,73,80),(float)(7*scale*layout.compact));
        Gdiplus::Pen ring(color(settings.accent),(float)(4*scale*layout.compact));
        g.DrawEllipse(&track,(float)cx-radius,(float)cy-radius,radius*2,radius*2);
        g.DrawEllipse(&ring,(float)cx-radius,(float)cy-radius,radius*2,radius*2);
    }
    HFONT font=CreateFontW(-std::max(1,(int)std::lround(layout.font*scale)),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,UI_FONT_FACE);
    auto old=SelectObject(dc,font); SetBkMode(dc,TRANSPARENT); SetTextColor(dc,settings.fg);
    for(const auto& c:layout.cards) {
        RECT text{(LONG)std::lround(cx+(c.x-c.width/2+11*layout.compact)*scale),(LONG)std::lround(cy+(c.y-c.height/2)*scale),
            (LONG)std::lround(cx+(c.x+c.width/2-11*layout.compact)*scale),(LONG)std::lround(cy+(c.y+c.height/2)*scale)};
        DrawTextW(dc,c.label.c_str(),-1,&text,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_NOCLIP);
    }
    SelectObject(dc,old); DeleteObject(font);
}
LRESULT CALLBACK OverlayProc(HWND h,UINT m,WPARAM w,LPARAM l) {
    if(m==WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if(m==WM_NCHITTEST) return HTTRANSPARENT;
    if(m==WM_ERASEBKGND) return 1;
    if(m==WM_PAINT) {
        PAINTSTRUCT ps; HDC dc=BeginPaint(h,&ps); RECT r; GetClientRect(h,&r);
        HDC mem=CreateCompatibleDC(dc); HBITMAP bmp=CreateCompatibleBitmap(dc,r.right,r.bottom); HGDIOBJ old=SelectObject(mem,bmp);
        HBRUSH key=CreateSolidBrush(RGB(1,2,3)); FillRect(mem,&r,key); DeleteObject(key);
        const auto& settings=held&&!cancelled?MenuAt(activeMenu):config;
        const Profile* p=held&&!cancelled&&activeProfile>=0?&settings.profiles[activeProfile]:nullptr;
        PaintPie(mem,r,selected,p,false,settings);
        BitBlt(dc,0,0,r.right,r.bottom,mem,0,0,SRCCOPY); SelectObject(mem,old); DeleteObject(bmp); DeleteDC(mem); EndPaint(h,&ps); return 0;
    }
    return DefWindowProcW(h,m,w,l);
}

enum { ID_PROFILES=100,ID_ADD,ID_REMOVE,ID_NAME,ID_EXE,ID_TITLE,ID_EXCLUDED,ID_LABEL,ID_KIND,ID_VALUE,
    ID_EXPORT,ID_IMPORT,ID_AUTO,ID_BG,ID_FG,ID_ACCENT,ID_DELAY,ID_RADIUS,ID_DEAD,ID_FONT,ID_PREVIEW,ID_ELEVATE,ID_TRIGGER,
    ID_APPLICATION_GROUP,ID_ITEM_GROUP,ID_TRIGGER_GROUP,ID_GENERAL_GROUP,ID_PREVIEW_GROUP,ID_MENU_PLUS,ID_MENU_TAB,ID_MENU_CLOSE=ID_MENU_TAB+MAX_MENUS };
Gdiplus::Color UiColor(COLORREF c) { return Gdiplus::Color(255,GetRValue(c),GetGValue(c),GetBValue(c)); }
void FillRounded(HDC dc,const RECT& rect,COLORREF fill,COLORREF border,int radius=UI_CORNER_RADIUS) {
    Gdiplus::Graphics g(dc); g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    Gdiplus::GraphicsPath path; float scale=GetDpiForWindow(mainWindow)/96.0f;
    float corner=std::min({radius*scale,(rect.right-rect.left-1)/2.0f,(rect.bottom-rect.top-1)/2.0f});
    RoundedCard(path,(float)rect.left+.5f,(float)rect.top+.5f,(float)(rect.right-rect.left)-1,(float)(rect.bottom-rect.top)-1,corner);
    Gdiplus::SolidBrush brush(UiColor(fill)); g.FillPath(&brush,&path);
    Gdiplus::Pen pen(UiColor(border),scale); g.DrawPath(&pen,&path);
}
bool InPanel(HWND child) {
    RECT r; GetWindowRect(child,&r); POINT center{(r.left+r.right)/2,(r.top+r.bottom)/2};
    for(HWND panel:editorPanels) { RECT p; GetWindowRect(panel,&p); if(PtInRect(&p,center)) return true; }
    return false;
}
// Draw the whole control off-screen so its background and content appear together.
struct PaintBuffer {
    HDC target=nullptr, memory=nullptr; HBITMAP bitmap=nullptr; HGDIOBJ previous=nullptr; RECT bounds{};
    PaintBuffer(HDC dc,const RECT& r):target(dc),bounds(r) {
        int width=r.right-r.left,height=r.bottom-r.top;
        if(width<=0||height<=0) return;
        memory=CreateCompatibleDC(dc); if(!memory) return;
        bitmap=CreateCompatibleBitmap(dc,width,height);
        if(!bitmap) { DeleteDC(memory); memory=nullptr; return; }
        previous=SelectObject(memory,bitmap);
        SetViewportOrgEx(memory,-r.left,-r.top,nullptr);
    }
    HDC Get() const { return memory?memory:target; }
    ~PaintBuffer() {
        if(!memory) return;
        BitBlt(target,bounds.left,bounds.top,bounds.right-bounds.left,bounds.bottom-bounds.top,memory,bounds.left,bounds.top,SRCCOPY);
        SelectObject(memory,previous); DeleteObject(bitmap); DeleteDC(memory);
    }
};
LRESULT CALLBACK EditFrameProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR edit) {
    if(m==WM_ERASEBKGND) return 1;
    if(m==WM_LBUTTONDOWN) { SetFocus((HWND)edit); return 0; }
    if(m==WM_PAINT||m==WM_PRINTCLIENT) {
        PAINTSTRUCT ps;
        HDC target=m==WM_PAINT?BeginPaint(h,&ps):(HDC)w;
        RECT bounds; GetClientRect(h,&bounds);
        {
            PaintBuffer buffer(target,bounds);
            HDC dc=buffer.Get();
            FillRect(dc,&bounds,InPanel(h)?panelBrush:darkBrush);
            FillRounded(dc,bounds,UI_FIELD,GetFocus()==(HWND)edit?UI_BLUE:UI_FIELD);
        }
        if(m==WM_PAINT) EndPaint(h,&ps);
        return 0;
    }
    return DefSubclassProc(h,m,w,l);
}
LRESULT CALLBACK SkinControl(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR kind,DWORD_PTR) {
    if(m==WM_NCDESTROY) { if(kind==3) RemovePropW(h,L"PieMenu.Hover"); if(kind==2) RemovePropW(h,L"PieMenu.Checked"); RemoveWindowSubclass(h,SkinControl,kind); return DefSubclassProc(h,m,w,l); }
    if(kind==2&&m==BM_GETCHECK) return GetPropW(h,L"PieMenu.Checked")?BST_CHECKED:BST_UNCHECKED;
    if(kind==2&&m==BM_SETCHECK) {
        if(w==BST_CHECKED) SetPropW(h,L"PieMenu.Checked",(HANDLE)1);
        else RemovePropW(h,L"PieMenu.Checked");
        InvalidateRect(h,nullptr,FALSE);
        return 0;
    }
    // Only push buttons have a hover appearance. Repaint once on entry and once
    // on exit; mouse movement within a control does not change its appearance.
    if(kind==3&&m==WM_MOUSEMOVE&&!GetPropW(h,L"PieMenu.Hover")) {
        TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,h,0};
        if(TrackMouseEvent(&track)) { SetPropW(h,L"PieMenu.Hover",(HANDLE)1); InvalidateRect(h,nullptr,FALSE); }
    }
    if(kind==3&&m==WM_MOUSELEAVE&&GetPropW(h,L"PieMenu.Hover")) { RemovePropW(h,L"PieMenu.Hover"); InvalidateRect(h,nullptr,FALSE); }
    if((kind==1||kind==2||kind==3)&&(m==WM_SETFOCUS||m==WM_KILLFOCUS)) InvalidateRect(h,nullptr,FALSE);
    if(m==WM_ERASEBKGND&&(kind==1||kind==2||kind==3||kind==5)) return 1;
    if(m==WM_PAINT&&(kind==1||kind==5)) {
        PAINTSTRUCT ps; HDC target=BeginPaint(h,&ps); RECT r; GetClientRect(h,&r);
        {
        PaintBuffer buffer(target,r); HDC dc=buffer.Get();
        FillRect(dc,&r,InPanel(h)?panelBrush:darkBrush);
        HFONT old=(HFONT)SelectObject(dc,uiFont); SetBkMode(dc,TRANSPARENT); SetTextColor(dc,UI_TEXT);
        int dpi=(int)GetDpiForWindow(h); auto s=[&](int value){return MulDiv(value,dpi,96);};
        auto title=Text(h);
        if(kind==1) {
            FillRounded(dc,r,UI_DROPDOWN,GetFocus()==h?UI_BLUE:UI_DROPDOWN);
            RECT text=r; text.left+=s(8); text.right-=s(27);
            DrawTextW(dc,title.c_str(),-1,&text,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);
            HPEN pen=CreatePen(PS_SOLID,s(1),UI_TEXT); auto oldPen=SelectObject(dc,pen);
            int x=r.right-s(13),y=r.bottom/2; MoveToEx(dc,x-s(4),y-s(2),nullptr); LineTo(dc,x,y+s(2)); LineTo(dc,x+s(4),y-s(2));
            SelectObject(dc,oldPen); DeleteObject(pen);
        } else {
            DrawTextW(dc,title.c_str(),-1,&r,DT_RIGHT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
        }
        SelectObject(dc,old);
        }
        EndPaint(h,&ps); return 0;
    }
    LRESULT result=DefSubclassProc(h,m,w,l);
    if((kind==1&&(m==WM_LBUTTONUP||m==WM_KEYUP||m==CB_SETCURSEL||m==WM_SETTEXT))||
       (kind==2&&(m==WM_LBUTTONUP||m==WM_KEYUP||m==BM_SETCHECK||m==WM_SETTEXT))||
       (kind==3&&(m==WM_LBUTTONUP||m==WM_KEYUP||m==WM_SETTEXT))) InvalidateRect(h,nullptr,FALSE);
    return result;
}
void PaintCheckbox(const DRAWITEMSTRUCT& d) {
    PaintBuffer buffer(d.hDC,d.rcItem);
    HDC dc=buffer.Get();
    const RECT& bounds=d.rcItem;
    FillRect(dc,&bounds,InPanel(d.hwndItem)?panelBrush:darkBrush);
    auto scale=[dpi=GetDpiForWindow(d.hwndItem)](int value){ return MulDiv(value,dpi,96); };
    int side=scale(15),top=bounds.top+(bounds.bottom-bounds.top-side)/2;
    RECT box{bounds.left+scale(1),top,bounds.left+scale(1)+side,top+side};
    bool checked=SendMessageW(d.hwndItem,BM_GETCHECK,0,0)==BST_CHECKED;
    COLORREF fill=checked?UI_BLUE:UI_FIELD;
    if(d.itemState&ODS_SELECTED) fill=checked?RGB(62,94,140):RGB(96,96,96);
    FillRounded(dc,box,fill,(d.itemState&ODS_FOCUS)?UI_TEXT:fill);
    if(checked) {
        HPEN pen=CreatePen(PS_SOLID,scale(2),UI_TEXT);
        auto oldPen=SelectObject(dc,pen);
        MoveToEx(dc,box.left+scale(3),box.top+scale(7),nullptr);
        LineTo(dc,box.left+scale(6),box.top+scale(10));
        LineTo(dc,box.left+scale(12),box.top+scale(4));
        SelectObject(dc,oldPen);
        DeleteObject(pen);
    }
    auto oldFont=SelectObject(dc,uiFont);
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,UI_TEXT);
    RECT text=bounds; text.left+=scale(23);
    auto title=Text(d.hwndItem);
    DrawTextW(dc,title.c_str(),-1,&text,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
    SelectObject(dc,oldFont);
}
bool HasButtonIcon(UINT id) {
    return id==ID_ADD||id==ID_REMOVE||id==ID_IMPORT||id==ID_EXPORT||id==IDCANCEL;
}
void PaintButtonIcon(HDC dc,UINT id,float x,float y,float size) {
    Gdiplus::Graphics g(dc); g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    Gdiplus::Pen pen(Gdiplus::Color(255,GetRValue(UI_TEXT),GetGValue(UI_TEXT),GetBValue(UI_TEXT)),size/10);
    pen.SetStartCap(Gdiplus::LineCapRound); pen.SetEndCap(Gdiplus::LineCapRound); pen.SetLineJoin(Gdiplus::LineJoinRound);
    auto line=[&](float a,float b,float c,float d) { g.DrawLine(&pen,x+a*size,y+b*size,x+c*size,y+d*size); };
    if(id==ID_ADD) { line(.5f,.15f,.5f,.85f); line(.15f,.5f,.85f,.5f); }
    else if(id==ID_REMOVE) {
        line(.15f,.25f,.85f,.25f); line(.35f,.1f,.65f,.1f);
        line(.25f,.35f,.3f,.9f); line(.3f,.9f,.7f,.9f); line(.7f,.9f,.75f,.35f);
        line(.43f,.43f,.43f,.75f); line(.57f,.43f,.57f,.75f);
    } else if(id==ID_IMPORT||id==ID_EXPORT) {
        line(.15f,.65f,.15f,.9f); line(.15f,.9f,.85f,.9f); line(.85f,.9f,.85f,.65f);
        if(id==ID_IMPORT) { line(.5f,.1f,.5f,.7f); line(.28f,.48f,.5f,.7f); line(.5f,.7f,.72f,.48f); }
        else { line(.5f,.7f,.5f,.1f); line(.28f,.32f,.5f,.1f); line(.5f,.1f,.72f,.32f); }
    } else {
        line(.15f,.1f,.75f,.1f); line(.75f,.1f,.9f,.25f); line(.9f,.25f,.9f,.9f);
        line(.9f,.9f,.15f,.9f); line(.15f,.9f,.15f,.1f);
        line(.35f,.1f,.35f,.38f); line(.35f,.38f,.68f,.38f); line(.68f,.38f,.68f,.1f);
        line(.33f,.9f,.33f,.6f); line(.33f,.6f,.72f,.6f); line(.72f,.6f,.72f,.9f);
    }
}
RECT TabCloseRect(HWND tab,RECT bounds) {
    bounds.left=bounds.right-MulDiv(22,GetDpiForWindow(tab),96);
    return bounds;
}
LRESULT CALLBACK MenuTabProc(HWND h,UINT message,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR) {
    RECT bounds{}; GetClientRect(h,&bounds);
    POINT point{GET_X_LPARAM(l),GET_Y_LPARAM(l)};
    RECT close=TabCloseRect(h,bounds);
    bool over=menus.size()>1&&PtInRect(&close,point);
    if(message==WM_MOUSEMOVE||message==WM_MOUSELEAVE) {
        bool hover=message==WM_MOUSEMOVE&&over;
        if(hover!=(GetPropW(h,L"PieMenu.CloseHover")!=nullptr)) {
            if(hover) SetPropW(h,L"PieMenu.CloseHover",(HANDLE)1);
            else RemovePropW(h,L"PieMenu.CloseHover");
            InvalidateRect(h,nullptr,FALSE);
        }
    }
    if((message==WM_LBUTTONDOWN||message==WM_LBUTTONDBLCLK)&&over) {
        SetFocus(h);
        SetCapture(h);
        SetPropW(h,L"PieMenu.ClosePress",(HANDLE)1);
        InvalidateRect(h,nullptr,FALSE);
        return 0;
    }
    if(message==WM_LBUTTONUP&&RemovePropW(h,L"PieMenu.ClosePress")) {
        ReleaseCapture();
        InvalidateRect(h,nullptr,FALSE);
        if(over) PostMessageW(mainWindow,WM_COMMAND,MAKEWPARAM(ID_MENU_CLOSE+GetDlgCtrlID(h)-ID_MENU_TAB,BN_CLICKED),(LPARAM)h);
        return 0;
    }
    if(message==WM_KEYDOWN&&w==VK_DELETE&&menus.size()>1) {
        if(!(l&(1L<<30))) PostMessageW(mainWindow,WM_COMMAND,MAKEWPARAM(ID_MENU_CLOSE+GetDlgCtrlID(h)-ID_MENU_TAB,BN_CLICKED),(LPARAM)h);
        return 0;
    }
    if(message==WM_CAPTURECHANGED&&RemovePropW(h,L"PieMenu.ClosePress")) InvalidateRect(h,nullptr,FALSE);
    if(message==WM_NCDESTROY) {
        RemovePropW(h,L"PieMenu.CloseHover");
        RemovePropW(h,L"PieMenu.ClosePress");
    }
    return DefSubclassProc(h,message,w,l);
}
void PaintButton(const DRAWITEMSTRUCT& input,bool confirmation=false) {
    PaintBuffer buffer(input.hDC,input.rcItem); DRAWITEMSTRUCT d=input; d.hDC=buffer.Get();
    FillRect(d.hDC,&d.rcItem,InPanel(d.hwndItem)?panelBrush:darkBrush);
    POINT cursor; GetCursorPos(&cursor); ScreenToClient(d.hwndItem,&cursor);
    bool hover=PtInRect(&d.rcItem,cursor)!=0,selected=(d.itemState&ODS_SELECTED)!=0;
    bool tab=d.CtlID>=ID_MENU_TAB&&d.CtlID<ID_MENU_CLOSE;
    bool close=tab&&menus.size()>1;
    RECT closeBounds=TabCloseRect(d.hwndItem,d.rcItem);
    bool closeHover=close&&hover&&PtInRect(&closeBounds,cursor);
    bool highlighted=confirmation?d.CtlID==IDYES:d.CtlID==IDCANCEL||d.CtlID==(UINT)(ID_MENU_TAB+editMenu);
    COLORREF fill=highlighted?UI_BLUE:RGB(80,80,80);
    if(hover&&!closeHover) fill=highlighted?RGB(83,130,196):RGB(96,96,96);
    if(selected) fill=RGB(62,94,140);
    FillRounded(d.hDC,d.rcItem,fill,(d.itemState&ODS_FOCUS)?RGB(140,170,210):fill);
    if(close||d.CtlID==ID_MENU_PLUS) {
        Gdiplus::Graphics graphics(d.hDC);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        float scale=GetDpiForWindow(d.hwndItem)/96.0f;
        bool pressed=close&&GetPropW(d.hwndItem,L"PieMenu.ClosePress")!=nullptr;
        Gdiplus::Color color=pressed&&closeHover?Gdiplus::Color(255,255,155,145):
            closeHover?Gdiplus::Color(255,255,255,255):close?Gdiplus::Color(255,198,198,198):UiColor(UI_TEXT);
        Gdiplus::Pen pen(color,(closeHover?1.8f:1.35f)*scale);
        const RECT& glyph=close?closeBounds:d.rcItem;
        float x=(glyph.left+glyph.right)*0.5f;
        float y=(glyph.top+glyph.bottom)*0.5f;
        float half=3.5f*scale;
        if(close) {
            graphics.DrawLine(&pen,x-half,y-half,x+half,y+half);
            graphics.DrawLine(&pen,x-half,y+half,x+half,y-half);
        } else {
            graphics.DrawLine(&pen,x-half,y,x+half,y);
            graphics.DrawLine(&pen,x,y-half,x,y+half);
            return;
        }
    }
    auto old=SelectObject(d.hDC,uiFont); SetBkMode(d.hDC,TRANSPARENT); SetTextColor(d.hDC,UI_TEXT);
    if(d.CtlID==ID_BG||d.CtlID==ID_FG||d.CtlID==ID_ACCENT) {
        RECT swatch=d.rcItem; int inset=MulDiv(5,(int)GetDpiForWindow(mainWindow),96); InflateRect(&swatch,-inset,-inset);
        COLORREF color=d.CtlID==ID_BG?config.bg:d.CtlID==ID_FG?config.fg:config.accent; FillRounded(d.hDC,swatch,color,color);
    } else {
        auto title=Text(d.hwndItem); RECT r=d.rcItem;
        if(tab) {
            int dpi=GetDpiForWindow(d.hwndItem);
            if(menus.size()>1) r.right-=MulDiv(22,dpi,96);
            OffsetRect(&r,0,-MulDiv(1,dpi,96));
        }
        UINT align=DT_CENTER;
        UINT iconId=confirmation?(d.CtlID==IDYES?ID_REMOVE:0):d.CtlID;
        if(HasButtonIcon(iconId)) {
            int dpi=GetDpiForWindow(d.hwndItem), icon=MulDiv(14,dpi,96),gap=MulDiv(7,dpi,96);
            SIZE textSize{}; GetTextExtentPoint32W(d.hDC,title.c_str(),(int)title.size(),&textSize);
            int left=r.left+((r.right-r.left)-icon-gap-textSize.cx)/2;
            PaintButtonIcon(d.hDC,iconId,(float)left,(float)(r.top+(r.bottom-r.top-icon)/2),(float)icon);
            r.left=left+icon+gap;
            align=DT_LEFT;
        }
        DrawTextW(d.hDC,title.c_str(),-1,&r,align|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);
    }
    SelectObject(d.hDC,old);
}
LRESULT CALLBACK TextEditProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR frame) {
    if(frame&&m==WM_NCDESTROY) RemovePropW(h,L"PieMenu.EditFrame");
    if(frame&&(m==WM_SETFOCUS||m==WM_KILLFOCUS)) InvalidateRect((HWND)frame,nullptr,FALSE);
    // Ctrl+A arrives as character 1 in both regular and inline edit controls.
    if(m==WM_CHAR&&w==1) { SendMessageW(h,EM_SETSEL,0,-1); return 0; }
    return DefSubclassProc(h,m,w,l);
}
HWND Control(const wchar_t* cls,const wchar_t* text,int x,int y,int width,int height,int id,DWORD style=0) {
    UINT dpi=GetDpiForWindow(mainWindow); auto s=[&](int v) { return MulDiv(v,dpi,96); };
    bool edit=wcscmp(cls,L"EDIT")==0,combo=wcscmp(cls,L"COMBOBOX")==0,button=wcscmp(cls,L"BUTTON")==0;
    if(edit&&(id==ID_DELAY||id==ID_RADIUS||id==ID_DEAD||id==ID_FONT)) style|=ES_CENTER;
    bool check=button&&(style&BS_TYPEMASK)==BS_AUTOCHECKBOX;
    if(combo) style|=CBS_OWNERDRAWFIXED|CBS_HASSTRINGS;
    if(button) style=(style&~BS_TYPEMASK)|BS_OWNERDRAW;
    HWND frame=nullptr;
    if(edit&&id!=ID_LABEL) {
        // The native editor occupies only the flat interior of the painted field.
        frame=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS|SS_NOTIFY,
            s(x),s(y),s(width),s(height),mainWindow,nullptr,instance,nullptr);
        x+=5; y+=2; width-=10; height-=4;
    }
    HWND c=CreateWindowExW(0,cls,text,
        WS_CHILD|WS_VISIBLE|style,s(x),s(y),s(width),s(height),mainWindow,(HMENU)(INT_PTR)id,instance,nullptr);
    SendMessageW(c,WM_SETFONT,(WPARAM)uiFont,TRUE);
    if(edit) SendMessageW(c,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(s(3),s(3)));
    if(combo||check||button) SetWindowSubclass(c,SkinControl,combo?1:check?2:3,0);
    if(edit) SetWindowSubclass(c,TextEditProc,8,(DWORD_PTR)frame);
    if(frame) {
        SetPropW(c,L"PieMenu.EditFrame",frame);
        SetWindowSubclass(frame,EditFrameProc,9,(DWORD_PTR)c);
        SetWindowPos(c,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        // Keep the frame above the group panel and directly beneath its editor.
        SetWindowPos(frame,c,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    }
    return c;
}
void Label(const wchar_t* t,int x,int y,int width=210) { Control(L"STATIC",t,x,y,width,22,0); }
HWND Edit(int x,int y,int width,int id) { return Control(L"EDIT",L"",x,y,width,26,id,WS_TABSTOP|ES_AUTOHSCROLL); }
void Parameter(const wchar_t* text,int x,int y,int width) { HWND label=Control(L"STATIC",text,x,y,width,26,0,SS_RIGHT); SetWindowSubclass(label,SkinControl,5,0); }
void Button(const wchar_t* t,int x,int y,int width,int id) { Control(L"BUTTON",t,x,y,width,28,id,WS_TABSTOP); }
void Group(const wchar_t* title,int x,int y,int width,int height,int id) {
    HWND group=Control(L"STATIC",title,x,y,width,height,id,SS_OWNERDRAW|WS_CLIPSIBLINGS);
    SetWindowPos(group,HWND_BOTTOM,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    editorPanels.push_back(group);
}
void PaintGroup(const DRAWITEMSTRUCT& d) {
    FillRect(d.hDC,&d.rcItem,darkBrush);
    float scale=GetDpiForWindow(mainWindow)/96.0f;
    {
        Gdiplus::Graphics g(d.hDC); g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::GraphicsPath path;
        RoundedCard(path,(float)d.rcItem.left+scale,(float)d.rcItem.top+scale,
            (float)(d.rcItem.right-d.rcItem.left)-2*scale,(float)(d.rcItem.bottom-d.rcItem.top)-2*scale,9*scale);
        Gdiplus::SolidBrush fill(UiColor(UI_PANEL)); g.FillPath(&fill,&path);
        Gdiplus::Pen border(Gdiplus::Color(255,76,76,76),scale); g.DrawPath(&border,&path);
    }
    LOGFONTW desc{}; GetObjectW(uiFont,sizeof(desc),&desc); desc.lfWeight=FW_SEMIBOLD;
    HFONT font=CreateFontIndirectW(&desc); auto old=SelectObject(d.hDC,font);
    SetBkMode(d.hDC,TRANSPARENT); SetTextColor(d.hDC,UI_TEXT);
    RECT title=d.rcItem; title.left+=(int)(16*scale); title.top+=(int)(11*scale); title.bottom=title.top+(int)(22*scale);
    auto text=Text(d.hwndItem); DrawTextW(d.hDC,text.c_str(),-1,&title,DT_LEFT|DT_SINGLELINE|DT_NOPREFIX);
    SelectObject(d.hDC,old); DeleteObject(font);
}
bool AutoStart() {
    HKEY key; if(RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS) return false;
    wchar_t value[32768]; DWORD size=sizeof(value); bool yes=RegQueryValueExW(key,L"PieMenu",nullptr,nullptr,(BYTE*)value,&size)==ERROR_SUCCESS; RegCloseKey(key); return yes;
}
bool SetAutoStart(bool enabled) {
    HKEY key; if(RegCreateKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr)!=ERROR_SUCCESS) return false;
    wstring value=L"\""+ExePath()+L"\" --background";
    LSTATUS result=enabled?RegSetValueExW(key,L"PieMenu",0,REG_SZ,(BYTE*)value.c_str(),(DWORD)((value.size()+1)*2)):RegDeleteValueW(key,L"PieMenu");
    RegCloseKey(key); return result==ERROR_SUCCESS||(!enabled&&result==ERROR_FILE_NOT_FOUND);
}
void LoadSector() {
    loading=true; Action a; if(editProfile>=0) a=config.profiles[editProfile].actions[editSector];
    SetText(labelEdit,a.label); SendMessageW(kindBox,CB_SETCURSEL,a.kind,0); SetText(valueEdit,a.value);
    if(itemHint1&&itemHint2) {
        const wchar_t* first=L""; const wchar_t* second=L"";
        if(a.kind==1) { first=L"Ctrl+S, Alt+Up, F3"; second=L"Use + between keys."; }
        else if(a.kind==2) { first=L"Types in the active app."; second=L"Enter one line of text."; }
        else if(a.kind==3) { first=L"Full path to a file."; second=L"Opens in its default app."; }
        else if(a.kind==4) { first=L"Application path (.exe)."; second=L"No launch arguments."; }
        else if(a.kind==5) { first=L"Full URL, including https://"; second=L"Opens in your browser."; }
        SetWindowTextW(itemHint1,first); SetWindowTextW(itemHint2,second);
    }
    loading=false;
}
void LoadProfile() {
    loading=true; Profile p; if(editProfile>=0) p=config.profiles[editProfile];
    SetText(nameEdit,p.name); SetText(exeEdit,p.exe); SetText(titleEdit,p.title); SendMessageW(excludedBox,BM_SETCHECK,p.excluded?BST_CHECKED:BST_UNCHECKED,0);
    for(HWND control:{nameEdit,exeEdit,titleEdit,GetDlgItem(mainWindow,ID_REMOVE)}) EnableWindow(control,editProfile>=0&&!p.global);
    EnableWindow(excludedBox,editProfile>=0);
    loading=false; InvalidateRect(preview,nullptr,FALSE); LoadSector();
}
void RefreshProfiles() {
    loading=true; SendMessageW(profilesBox,CB_RESETCONTENT,0,0);
    for(auto& p:config.profiles) { wstring t=(p.excluded?L"⏸ ":L"")+p.name; SendMessageW(profilesBox,CB_ADDSTRING,0,(LPARAM)t.c_str()); }
    if(config.profiles.empty()) editProfile=-1; else editProfile=std::clamp(editProfile,0,(int)config.profiles.size()-1);
    SendMessageW(profilesBox,CB_SETCURSEL,editProfile,0); loading=false; LoadProfile();
}
void LoadGeneral() {
    loading=true;
    SetText(delayEdit,std::to_wstring(config.delay)); SetText(radiusEdit,std::to_wstring(config.radius));
    SetText(deadEdit,std::to_wstring(config.dead)); SetText(fontEdit,std::to_wstring(config.font));
    SendMessageW(autoBox,BM_SETCHECK,AutoStart()?BST_CHECKED:BST_UNCHECKED,0); loading=false;
    UpdateTriggerLabel();
}
void ReadGeneral() {
    config.delay=Number(delayEdit,50,1500,150); config.radius=Number(radiusEdit,60,400,170);
    config.dead=Number(deadEdit,15,90,36); config.font=Number(fontEdit,9,28,14);
}
bool Validate(const Settings& settings) {
    for(auto& p:settings.profiles) {
        if(!p.global&&p.exe.empty()&&p.title.empty()) { MessageBoxW(mainWindow,L"Enter an executable name or window title for each application.",L"PieMenu",MB_ICONWARNING); return false; }
        if(p.excluded) continue;
        for(auto& a:p.actions) {
            std::vector<WORD> keys;
            if(a.kind==1&&!Shortcut(a.value,keys)) { wstring msg=p.name+L": invalid shortcut for '"+a.label+L"'. Example: Ctrl+Shift+N."; MessageBoxW(mainWindow,msg.c_str(),L"PieMenu",MB_ICONWARNING); return false; }
        }
    }
    return true;
}
bool ValidateMenus() {
    for(int i=0;i<(int)menus.size();++i) if(!Validate(MenuAt(i))) return false;
    return true;
}
bool SaveSettings() {
    ReadGeneral(); if(!ValidateMenus()) return false;
    if(!Save(configPath)) { MessageBoxW(mainWindow,L"Could not save settings.",L"PieMenu",MB_ICONERROR); return false; }
    if(!SetAutoStart(SendMessageW(autoBox,BM_GETCHECK,0,0)==BST_CHECKED)) { MessageBoxW(mainWindow,L"Settings saved, but startup could not be updated.",L"PieMenu",MB_ICONWARNING); return false; }
    dirty=false; LoadGeneral(); return true;
}
bool PickFile(bool save,wstring& path) {
    wchar_t b[32768]=L"PieMenu.ini"; OPENFILENAMEW of{sizeof(of)}; of.hwndOwner=mainWindow; of.lpstrFile=b; of.nMaxFile=32768;
    of.lpstrFilter=L"PieMenu settings (*.ini)\0*.ini\0\0"; of.lpstrDefExt=L"ini";
    of.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    bool ok=save?GetSaveFileNameW(&of)!=0:GetOpenFileNameW(&of)!=0; if(ok) path=b; return ok;
}
void ChooseColor(COLORREF& color) {
    static COLORREF custom[16]{}; CHOOSECOLORW c{sizeof(c)}; c.hwndOwner=mainWindow; c.rgbResult=color; c.lpCustColors=custom; c.Flags=CC_FULLOPEN|CC_RGBINIT;
    if(ChooseColorW(&c)) { color=c.rgbResult; dirty=true; InvalidateRect(preview,nullptr,FALSE); }
}
wstring inlineOriginal;
HFONT inlineFont=nullptr;
void PositionInlineLabel() {
    if(editProfile<0) return;
    RECT r; GetClientRect(preview,&r);
    auto layout=LayoutCards(&config.profiles[editProfile]); double scale=LayoutScale(layout,r);
    const auto& c=layout.cards[editSector];
    int fontSize=std::max(1,(int)std::lround(layout.font*scale));
    HFONT next=CreateFontW(-fontSize,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,UI_FONT_FACE);
    SendMessageW(labelEdit,WM_SETFONT,(WPARAM)next,TRUE); if(inlineFont) DeleteObject(inlineFont); inlineFont=next;
    HDC dc=GetDC(labelEdit); auto old=SelectObject(dc,next); TEXTMETRICW tm{}; GetTextMetricsW(dc,&tm); SelectObject(dc,old); ReleaseDC(labelEdit,dc);
    int width=std::max(1,(int)std::floor((c.width-22)*scale)),height=tm.tmHeight;
    POINT point{(LONG)std::lround(r.right/2.0+c.x*scale-width/2.0),(LONG)std::lround(r.bottom/2.0+c.y*scale-height/2.0)};
    MapWindowPoints(preview,mainWindow,&point,1);
    SetWindowPos(labelEdit,HWND_TOP,point.x,point.y,width,height,SWP_NOACTIVATE);
}
LRESULT CALLBACK InlineLabelProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR) {
    if(m==WM_NCDESTROY) { if(inlineFont) DeleteObject(inlineFont); inlineFont=nullptr; }
    if(m==WM_GETDLGCODE) return DefSubclassProc(h,m,w,l)|DLGC_WANTALLKEYS;
    if(m==WM_KEYDOWN&&(w==VK_RETURN||w==VK_ESCAPE)) {
        if(w==VK_ESCAPE) SetWindowTextW(h,inlineOriginal.c_str());
        ShowWindow(h,SW_HIDE); SetFocus(preview); return 0;
    }
    if(m==WM_KILLFOCUS) ShowWindow(h,SW_HIDE);
    return DefSubclassProc(h,m,w,l);
}
LRESULT CALLBACK PreviewEditProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR) {
    // The buffered paint supplies the complete background with the finished frame.
    if(m==WM_ERASEBKGND) return 1;
    if(m==WM_LBUTTONDBLCLK&&editProfile>=0) {
        RECT r; GetClientRect(h,&r);
        auto layout=LayoutCards(&config.profiles[editProfile]);
        double scale=LayoutScale(layout,r);
        for(size_t i=0;i<layout.cards.size();i++) {
            auto& c=layout.cards[i];
            RECT box{(LONG)std::floor((r.right+r.left)/2.0+(c.x-c.width/2)*scale),
                     (LONG)std::floor((r.bottom+r.top)/2.0+(c.y-c.height/2)*scale),
                     (LONG)std::ceil((r.right+r.left)/2.0+(c.x+c.width/2)*scale),
                     (LONG)std::ceil((r.bottom+r.top)/2.0+(c.y+c.height/2)*scale)};
            POINT point{GET_X_LPARAM(l),GET_Y_LPARAM(l)};
            if(!PtInRect(&box,point)) continue;
            editSector=(int)i; LoadSector(); inlineOriginal=Text(labelEdit);
            PositionInlineLabel(); ShowWindow(labelEdit,SW_SHOW);
            SetFocus(labelEdit); SendMessageW(labelEdit,EM_SETSEL,0,-1);
            InvalidateRect(preview,nullptr,FALSE); return 0;
        }
    }
    return DefSubclassProc(h,m,w,l);
}
void RefreshMenuTabs() {
    if(!IsWindow(addMenuButton)) return;
    for(int i=0;i<MAX_MENUS;++i) {
        if(i<(int)menus.size()) {
            int trigger=MenuAt(i).trigger;
            wstring title=trigger==MOUSE_BACK?L"Mouse 4":trigger==MOUSE_FORWARD?L"Mouse 5":TriggerName(trigger);
            if(!trigger) title=L"Menu "+std::to_wstring(i+1);
            SetText(menuTabs[i],title);
            InvalidateRect(menuTabs[i],nullptr,FALSE);
            ShowWindow(menuTabs[i],SW_SHOW);
        } else ShowWindow(menuTabs[i],SW_HIDE);
    }
    RECT r{}; GetWindowRect(addMenuButton,&r);
    POINT pos{r.left,r.top}; ScreenToClient(mainWindow,&pos);
    int x=MulDiv(12+100*(int)menus.size(),GetDpiForWindow(mainWindow),96);
    SetWindowPos(addMenuButton,nullptr,x,pos.y,0,0,SWP_NOZORDER|SWP_NOSIZE|SWP_NOACTIVATE);
    ShowWindow(addMenuButton,menus.size()<MAX_MENUS?SW_SHOW:SW_HIDE);
}
void LoadMenuEditor() {
    bool startup=SendMessageW(autoBox,BM_GETCHECK,0,0)==BST_CHECKED;
    ShowWindow(labelEdit,SW_HIDE);
    recording=false;
    editProfile=0; editSector=0;
    LoadGeneral();
    SendMessageW(autoBox,BM_SETCHECK,startup?BST_CHECKED:BST_UNCHECKED,0);
    RefreshProfiles();
    RefreshMenuTabs();
    InvalidateRect(mainWindow,nullptr,FALSE);
}
void SelectMenu(int index) {
    if(index==editMenu||index<0||index>=(int)menus.size()) return;
    ReadGeneral();
    menus[editMenu]=std::move(config);
    config=std::move(menus[index]);
    editMenu=index;
    LoadMenuEditor();
}
void CreateEditor() {
    editorPanels.clear();
    uiFont=CreateFontW(-MulDiv(11,(int)GetDpiForWindow(mainWindow),72),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,UI_FONT_FACE);
    for(int i=0;i<MAX_MENUS;++i) {
        menuTabs[i]=Control(L"BUTTON",L"",12+100*i,12,94,28,ID_MENU_TAB+i,WS_TABSTOP|WS_CLIPSIBLINGS);
        SetWindowSubclass(menuTabs[i],MenuTabProc,10,0);
    }
    addMenuButton=Control(L"BUTTON",L"+",112,12,32,28,ID_MENU_PLUS,WS_TABSTOP);
    Group(L"PieMenu Button",12,12+TAB_HEIGHT,340,76,ID_TRIGGER_GROUP);
    Group(L"Application",12,100+TAB_HEIGHT,340,274,ID_APPLICATION_GROUP);
    Group(L"Item",364,360+TAB_HEIGHT,340,302,ID_ITEM_GROUP);
    Group(L"General",12,386+TAB_HEIGHT,340,276,ID_GENERAL_GROUP);
    Group(L"Preview",364,12+TAB_HEIGHT,340,336,ID_PREVIEW_GROUP);
    Parameter(L"Application",28,140+TAB_HEIGHT,100);
    profilesBox=Control(L"COMBOBOX",L"",140,140+TAB_HEIGHT,196,240,ID_PROFILES,CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP);
    SendMessageW(profilesBox,CB_SETMINVISIBLE,10,0);
    Parameter(L"Name",28,178+TAB_HEIGHT,100); nameEdit=Edit(140,178+TAB_HEIGHT,196,ID_NAME);
    Parameter(L"Executable",28,216+TAB_HEIGHT,100); exeEdit=Edit(140,216+TAB_HEIGHT,196,ID_EXE);
    Parameter(L"Window Title",28,254+TAB_HEIGHT,100); titleEdit=Edit(140,254+TAB_HEIGHT,196,ID_TITLE);
    excludedBox=Control(L"BUTTON",L"Disable Menu",140,292+TAB_HEIGHT,196,28,ID_EXCLUDED,BS_AUTOCHECKBOX|WS_TABSTOP);
    Button(L"Add",174,328+TAB_HEIGHT,68,ID_ADD); Button(L"Delete",254,328+TAB_HEIGHT,82,ID_REMOVE);
    Parameter(L"Button",28,50+TAB_HEIGHT,100);
    triggerButton=Control(L"BUTTON",L"PieMenu Button",140,50+TAB_HEIGHT,196,26,ID_TRIGGER,WS_TABSTOP);
    preview=Control(L"STATIC",L"",384,42+TAB_HEIGHT,300,300,ID_PREVIEW,SS_OWNERDRAW|SS_NOTIFY);
    labelEdit=Edit(0,0,100,ID_LABEL); ShowWindow(labelEdit,SW_HIDE);
    SendMessageW(labelEdit,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,0);
    SetWindowSubclass(labelEdit,InlineLabelProc,6,0);
    SetWindowSubclass(preview,PreviewEditProc,7,0);
    Parameter(L"Action",376,396+TAB_HEIGHT,100); kindBox=Control(L"COMBOBOX",L"",488,396+TAB_HEIGHT,196,180,ID_KIND,CBS_DROPDOWNLIST|WS_TABSTOP);
    for(const wchar_t* t:{L"Empty",L"Keyboard Shortcut",L"Type Text",L"Open File",L"Run App",L"Open URL"}) SendMessageW(kindBox,CB_ADDSTRING,0,(LPARAM)t);
    Parameter(L"Value",376,434+TAB_HEIGHT,100); valueEdit=Edit(488,434+TAB_HEIGHT,196,ID_VALUE);
    itemHint1=Control(L"STATIC",L"",488,472+TAB_HEIGHT,196,22,0); itemHint2=Control(L"STATIC",L"",488,506+TAB_HEIGHT,196,22,0);
    Parameter(L"Hold Delay (ms)",24,422+TAB_HEIGHT,120); delayEdit=Edit(156,422+TAB_HEIGHT,180,ID_DELAY);
    Parameter(L"Radius (px)",24,460+TAB_HEIGHT,120); radiusEdit=Edit(156,460+TAB_HEIGHT,180,ID_RADIUS);
    Parameter(L"Cancel Radius (px)",24,498+TAB_HEIGHT,120); deadEdit=Edit(156,498+TAB_HEIGHT,180,ID_DEAD);
    Parameter(L"Text Size (pt)",24,536+TAB_HEIGHT,120); fontEdit=Edit(156,536+TAB_HEIGHT,180,ID_FONT);
    Parameter(L"BG / Text / Accent",24,574+TAB_HEIGHT,120);
    Button(L"Background",156,574+TAB_HEIGHT,52,ID_BG); Button(L"Text",220,574+TAB_HEIGHT,52,ID_FG); Button(L"Highlight",284,574+TAB_HEIGHT,52,ID_ACCENT);
    autoBox=Control(L"BUTTON",L"Run on Startup",156,614+TAB_HEIGHT,180,28,ID_AUTO,BS_AUTOCHECKBOX|WS_TABSTOP);
    Button(L"Import",12,674+TAB_HEIGHT,112,ID_IMPORT); Button(L"Export",136,674+TAB_HEIGHT,112,ID_EXPORT);
    Button(L"Save",616,674+TAB_HEIGHT,88,IDCANCEL);
    LoadGeneral(); RefreshProfiles(); RefreshMenuTabs();
}
void AddTray() {
    tray={}; tray.cbSize=sizeof(tray); tray.hWnd=mainWindow; tray.uID=1; tray.uCallbackMessage=TRAY;
    tray.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP; tray.hIcon=appIcon;
    wcscpy_s(tray.szTip,L"lk_PieMenu"); Shell_NotifyIconW(NIM_ADD,&tray);
}
HICON CreateAppIcon() {
    if(HICON icon=(HICON)LoadImageW(instance,MAKEINTRESOURCEW(101),IMAGE_ICON,0,0,LR_DEFAULTSIZE)) return icon;
    return CopyIcon(LoadIconW(nullptr,IDI_APPLICATION));
}

void ScrollEditor(HWND h,int position) {
    SCROLLINFO si{sizeof(si),SIF_POS}; GetScrollInfo(h,SB_VERT,&si); int old=si.nPos;
    si.nPos=position; SetScrollInfo(h,SB_VERT,&si,TRUE); GetScrollInfo(h,SB_VERT,&si);
    ScrollWindowEx(h,0,old-si.nPos,nullptr,nullptr,nullptr,nullptr,SW_SCROLLCHILDREN|SW_INVALIDATE|SW_ERASE);
}
INT_PTR CALLBACK DeleteTabDialogProc(HWND dialog,UINT message,WPARAM w,LPARAM l) {
    switch(message) {
    case WM_INITDIALOG: {
        HWND owner=GetWindow(dialog,GW_OWNER);
        UINT dpi=GetDpiForWindow(dialog);
        auto scale=[dpi](int value) { return MulDiv(value,dpi,96); };
        SetWindowTextW(dialog,L"Remove Hotkey");
        BOOL dark=TRUE; DwmSetWindowAttribute(dialog,20,&dark,sizeof(dark));
        COLORREF caption=UI_ROOT,textColor=UI_TEXT;
        DwmSetWindowAttribute(dialog,35,&caption,sizeof(caption));
        DwmSetWindowAttribute(dialog,36,&textColor,sizeof(textColor));
        RECT bounds{0,0,scale(366),scale(120)},parent{};
        AdjustWindowRectExForDpi(&bounds,GetWindowLongW(dialog,GWL_STYLE),FALSE,GetWindowLongW(dialog,GWL_EXSTYLE),dpi);
        GetWindowRect(owner,&parent);
        int width=bounds.right-bounds.left,height=bounds.bottom-bounds.top;
        SetWindowPos(dialog,nullptr,(parent.left+parent.right-width)/2,(parent.top+parent.bottom-height)/2,
            width,height,SWP_NOZORDER|SWP_NOACTIVATE);
        auto control=[&](const wchar_t* cls,const wchar_t* label,DWORD style,int x,int y,int width,int height,int id) {
            HWND item=CreateWindowExW(0,cls,label,WS_VISIBLE|WS_CHILD|style,scale(x),scale(y),scale(width),scale(height),
                dialog,(HMENU)(INT_PTR)id,instance,nullptr);
            SendMessageW(item,WM_SETFONT,(WPARAM)uiFont,FALSE);
            return item;
        };
        control(L"STATIC",L"Remove the tab with its Pie Menus?",SS_LEFT|SS_NOPREFIX,18,18,330,48,-1);
        HWND cancel=control(L"BUTTON",L"Cancel",BS_OWNERDRAW|WS_TABSTOP,156,76,90,28,IDCANCEL);
        HWND remove=control(L"BUTTON",L"Delete",BS_OWNERDRAW|WS_TABSTOP,258,76,90,28,IDYES);
        SetWindowSubclass(cancel,SkinControl,3,0);
        SetWindowSubclass(remove,SkinControl,3,0);
        SendMessageW(dialog,DM_SETDEFID,IDCANCEL,0);
        SetFocus(cancel);
        return FALSE;
    }
    case WM_CTLCOLORDLG:
        return (INT_PTR)darkBrush;
    case WM_CTLCOLORSTATIC:
        SetTextColor((HDC)w,UI_TEXT); SetBkColor((HDC)w,UI_ROOT);
        return (INT_PTR)darkBrush;
    case WM_DRAWITEM:
        PaintButton(*(DRAWITEMSTRUCT*)l,true);
        return TRUE;
    case WM_COMMAND:
        if(LOWORD(w)==IDCANCEL||LOWORD(w)==IDYES) {
            EndDialog(dialog,LOWORD(w));
            return TRUE;
        }
        break;
    case WM_CLOSE:
        EndDialog(dialog,IDCANCEL);
        return TRUE;
    }
    return FALSE;
}
bool ConfirmDeleteTab(HWND owner) {
    struct alignas(DWORD) Template {
        DLGTEMPLATE dialog;
        WORD menu=0,windowClass=0,title=0;
    } layout{};
    layout.dialog.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME;
    layout.dialog.dwExtendedStyle=WS_EX_DLGMODALFRAME;
    layout.dialog.cx=200; layout.dialog.cy=80;
    return DialogBoxIndirectParamW(instance,&layout.dialog,owner,DeleteTabDialogProc,0)==IDYES;
}
void OpenEditor() { if(held) { cancelled=true; HidePie(); } ShowWindow(mainWindow,SW_RESTORE); SetForegroundWindow(mainWindow); }
bool CloseEditor() {
    recording=false; UpdateTriggerLabel();
    if(!SaveSettings()) return false;
    ShowWindow(mainWindow,SW_HIDE); return true;
}
LRESULT CALLBACK MainProc(HWND h,UINT m,WPARAM w,LPARAM l) {
    if(m==WM_DPICHANGED&&uiFont) {
        ReadGeneral(); bool start=SendMessageW(autoBox,BM_GETCHECK,0,0)==BST_CHECKED;
        loading=true; HWND child;
        while((child=GetWindow(h,GW_CHILD))!=nullptr) DestroyWindow(child);
        DeleteObject(uiFont); uiFont=nullptr;
        SCROLLINFO scroll{sizeof(scroll),SIF_POS}; scroll.nPos=0; SetScrollInfo(h,SB_VERT,&scroll,TRUE);
        auto r=*(RECT*)l; MONITORINFO mi{sizeof(mi)}; GetMonitorInfoW(MonitorFromRect(&r,MONITOR_DEFAULTTONEAREST),&mi);
        r.bottom=std::min(r.bottom,r.top+(mi.rcWork.bottom-mi.rcWork.top)-20);
        SetWindowPos(h,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE);
        CreateEditor(); SendMessageW(autoBox,BM_SETCHECK,start?BST_CHECKED:BST_UNCHECKED,0); loading=false; InvalidateRect(h,nullptr,TRUE); return 0;
    }
    if(m==WM_SIZE) {
        SCROLLINFO si{sizeof(si),SIF_RANGE|SIF_PAGE}; si.nMin=0; si.nMax=MulDiv(714+TAB_HEIGHT,(int)GetDpiForWindow(h),96)-1; si.nPage=HIWORD(l); SetScrollInfo(h,SB_VERT,&si,TRUE); return 0;
    }
    if(m==WM_VSCROLL||m==WM_MOUSEWHEEL) {
        SCROLLINFO si{sizeof(si),SIF_ALL}; GetScrollInfo(h,SB_VERT,&si); int p=si.nPos;
        int step=MulDiv(36,(int)GetDpiForWindow(h),96);
        if(m==WM_MOUSEWHEEL) p-=GET_WHEEL_DELTA_WPARAM(w)*step/WHEEL_DELTA;
        else switch(LOWORD(w)) { case SB_LINEUP:p-=step;break;case SB_LINEDOWN:p+=step;break;case SB_PAGEUP:p-=(int)si.nPage;break;case SB_PAGEDOWN:p+=(int)si.nPage;break;case SB_THUMBTRACK:p=si.nTrackPos;break;default:break; }
        ScrollEditor(h,p); return 0;
    }
    if(taskbarCreated&&m==taskbarCreated) { AddTray(); return 0; }
    if(m==OPEN_SETTINGS) { OpenEditor(); return 0; }
    if(m==RUN_ACTION) { Execute(pendingAction); return 0; }
    if(m==WM_TIMER) {
        if(w==1) { KillTimer(h,1); if(held) ShowPie(); }
        if(w==2&&visible) {
            if(GetForegroundWindow()!=target) { cancelled=true; HidePie(); }
            else { POINT p; GetCursorPos(&p); int s=Sector(p.x-center.x,p.y-center.y,overlayDead); if(s!=selected) { selected=s; InvalidateRect(overlay,nullptr,FALSE); } }
        }
        return 0;
    }
    if(m==WM_CLOSE) { CloseEditor(); return 0; }
    if(m==WM_ENDSESSION&&w) { if(hook) UnhookWindowsHookEx(hook); if(mouseHook) UnhookWindowsHookEx(mouseHook); Shell_NotifyIconW(NIM_DELETE,&tray); return 0; }
    if(m==TRAY&&(l==WM_RBUTTONUP||l==WM_LBUTTONDBLCLK)) {
        if(l==WM_LBUTTONDBLCLK) OpenEditor();
        else {
            HMENU menu=CreatePopupMenu(); AppendMenuW(menu,MF_STRING,1,L"Settings"); AppendMenuW(menu,MF_STRING|(paused?MF_CHECKED:0),2,L"Pause");
            AppendMenuW(menu,MF_SEPARATOR,0,nullptr); AppendMenuW(menu,MF_STRING,3,L"Exit"); POINT p; GetCursorPos(&p); SetForegroundWindow(h);
            int result=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,h,nullptr); DestroyMenu(menu); PostMessageW(h,WM_NULL,0,0);
            if(result==1) OpenEditor();
            if(result==2) { paused=!paused; if(held) { cancelled=true; HidePie(); } }
            if(result==3&&CloseEditor()) DestroyWindow(h);
        }
        return 0;
    }
    if(m==WM_COMMAND) {
        int id=LOWORD(w), event=HIWORD(w); if(loading) return 0;
        if((id==ID_AUTO||id==ID_EXCLUDED)&&event==BN_CLICKED) {
            HWND checkbox=(HWND)l;
            SendMessageW(checkbox,BM_SETCHECK,SendMessageW(checkbox,BM_GETCHECK,0,0)==BST_CHECKED?BST_UNCHECKED:BST_CHECKED,0);
        }
        if(id>=ID_MENU_TAB&&id<ID_MENU_TAB+MAX_MENUS) { SelectMenu(id-ID_MENU_TAB); }
        else if(id==ID_MENU_PLUS&&menus.size()<MAX_MENUS) {
            Settings next=config;
            next.trigger=0;
            next.profiles.clear();
            EnsureGlobal(next);
            menus.push_back(std::move(next));
            SelectMenu((int)menus.size()-1);
            dirty=true;
            SetFocus(triggerButton);
        }
        else if(id>=ID_MENU_CLOSE&&id<ID_MENU_CLOSE+(int)menus.size()&&menus.size()>1) {
            int removed=id-ID_MENU_CLOSE;
            if(ConfirmDeleteTab(h)) {
                if(removed==editMenu) SelectMenu(removed==0?1:removed-1);
                menus.erase(menus.begin()+removed);
                if(editMenu>removed) --editMenu;
                RefreshMenuTabs();
                SetFocus(menuTabs[editMenu]);
                dirty=true;
            }
        }
        else if(id==ID_PROFILES&&event==CBN_SELCHANGE) { editProfile=(int)SendMessageW(profilesBox,CB_GETCURSEL,0,0); editSector=0; LoadProfile(); }
        else if(id==ID_ADD) { if(config.profiles.size()>=100) return 0; Profile p; p.name=L"New Application"; config.profiles.push_back(p); editProfile=(int)config.profiles.size()-1; editSector=0; dirty=true; RefreshProfiles(); }
        else if(id==ID_REMOVE&&editProfile>=0&&!config.profiles[editProfile].global) {
            if(MessageBoxW(h,L"Delete the selected application rule?",L"PieMenu",MB_YESNO|MB_ICONQUESTION)==IDYES) { config.profiles.erase(config.profiles.begin()+editProfile); dirty=true; RefreshProfiles(); }
        }
        else if((event==EN_CHANGE&&(id==ID_NAME||id==ID_EXE||id==ID_TITLE||id==ID_LABEL||id==ID_VALUE))||id==ID_EXCLUDED||(id==ID_KIND&&event==CBN_SELCHANGE)) {
            if(editProfile<0) return 0;
            auto& p=config.profiles[editProfile]; dirty=true;
            p.name=Text(nameEdit); p.exe=Trim(Text(exeEdit)); p.title=Text(titleEdit); p.excluded=SendMessageW(excludedBox,BM_GETCHECK,0,0)==BST_CHECKED;
            auto& a=p.actions[editSector]; a.label=Text(labelEdit); a.kind=(int)SendMessageW(kindBox,CB_GETCURSEL,0,0); a.value=Text(valueEdit);
            if(id==ID_LABEL&&IsWindowVisible(labelEdit)) PositionInlineLabel();
            if(id==ID_KIND&&event==CBN_SELCHANGE) LoadSector();
            if(id==ID_NAME||id==ID_EXCLUDED) {
                loading=true; wstring t=(p.excluded?L"⏸ ":L"")+p.name; SendMessageW(profilesBox,CB_DELETESTRING,editProfile,0); SendMessageW(profilesBox,CB_INSERTSTRING,editProfile,(LPARAM)t.c_str()); SendMessageW(profilesBox,CB_SETCURSEL,editProfile,0); loading=false;
            }
            InvalidateRect(preview,nullptr,FALSE);
        }
        else if(event==EN_CHANGE&&(id==ID_DELAY||id==ID_RADIUS||id==ID_DEAD||id==ID_FONT)) { dirty=true; ReadGeneral(); InvalidateRect(preview,nullptr,FALSE); }
        else if(id==ID_AUTO) dirty=true;
        else if(id==ID_TRIGGER) { recording=true; UpdateTriggerLabel(); }
        else if(id==ID_BG) ChooseColor(config.bg); else if(id==ID_FG) ChooseColor(config.fg); else if(id==ID_ACCENT) ChooseColor(config.accent);
        else if(id==ID_EXPORT) { ReadGeneral(); if(!ValidateMenus()) return 0; wstring path; if(PickFile(true,path)&&!Save(path)) MessageBoxW(h,L"Export failed.",L"PieMenu",MB_ICONERROR); }
        else if(id==ID_IMPORT) {
            wstring path; if(PickFile(false,path)) {
                if(ReadInt(path,L"General",L"Version",0,0,100)!=1) { MessageBoxW(h,L"This is not a supported PieMenu settings file.",L"PieMenu",MB_ICONERROR); return 0; }
                if(MessageBoxW(h,L"Replace the current menus with settings from this file?",L"PieMenu",MB_YESNO|MB_ICONQUESTION)!=IDYES) return 0;
                LoadMenus(path); dirty=true; LoadMenuEditor();
            }
        }
        else if(id==IDCANCEL) CloseEditor();
        return 0;
    }
    if(m==WM_CTLCOLORSTATIC||m==WM_CTLCOLOREDIT||m==WM_CTLCOLORLISTBOX) {
        COLORREF bg=InPanel((HWND)l)?UI_PANEL:UI_ROOT; HBRUSH brush=InPanel((HWND)l)?panelBrush:darkBrush;
        if(m==WM_CTLCOLOREDIT||(m==WM_CTLCOLORSTATIC&&GetPropW((HWND)l,L"PieMenu.EditFrame"))) { bg=UI_FIELD; brush=fieldBrush; }
        if(m==WM_CTLCOLORLISTBOX||(HWND)l==profilesBox||(HWND)l==kindBox) { bg=UI_DROPDOWN; brush=dropdownBrush; }
        if((HWND)l==labelEdit) {
            bg=RGB((GetRValue(config.bg)*4+GetRValue(config.accent))/5,(GetGValue(config.bg)*4+GetGValue(config.accent))/5,(GetBValue(config.bg)*4+GetBValue(config.accent))/5);
            SetDCBrushColor((HDC)w,bg); SetTextColor((HDC)w,config.fg); SetBkColor((HDC)w,bg); return (LRESULT)GetStockObject(DC_BRUSH);
        }
        SetTextColor((HDC)w,UI_TEXT); SetBkColor((HDC)w,bg); return (LRESULT)brush;
    }
    if(m==WM_MEASUREITEM&&((MEASUREITEMSTRUCT*)l)->CtlType==ODT_COMBOBOX) { ((MEASUREITEMSTRUCT*)l)->itemHeight=MulDiv(24,(int)GetDpiForWindow(h),96); return TRUE; }
    if(m==WM_ERASEBKGND) { RECT r; GetClientRect(h,&r); FillRect((HDC)w,&r,darkBrush); return 1; }
    if(m==WM_DRAWITEM) {
        auto& d=*(DRAWITEMSTRUCT*)l;
        if(d.CtlType==ODT_BUTTON) {
            if(d.CtlID==ID_AUTO||d.CtlID==ID_EXCLUDED) PaintCheckbox(d);
            else PaintButton(d);
            return TRUE;
        }
        if(d.CtlType==ODT_COMBOBOX) {
            HBRUSH brush=CreateSolidBrush(d.itemState&ODS_SELECTED?UI_BLUE:UI_DROPDOWN); FillRect(d.hDC,&d.rcItem,brush); DeleteObject(brush);
            if(d.itemID!=(UINT)-1) {
                int length=(int)SendMessageW(d.hwndItem,CB_GETLBTEXTLEN,d.itemID,0);
                if(length>=0) { wstring text(length+1,L'\0'); SendMessageW(d.hwndItem,CB_GETLBTEXT,d.itemID,(LPARAM)text.data());
                    auto old=SelectObject(d.hDC,uiFont); SetTextColor(d.hDC,UI_TEXT); SetBkMode(d.hDC,TRANSPARENT); RECT r=d.rcItem; InflateRect(&r,-8,0);
                    DrawTextW(d.hDC,text.c_str(),length,&r,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS); SelectObject(d.hDC,old); }
            }
            return TRUE;
        }
        if(d.CtlID==ID_APPLICATION_GROUP||d.CtlID==ID_ITEM_GROUP||d.CtlID==ID_TRIGGER_GROUP||d.CtlID==ID_GENERAL_GROUP||d.CtlID==ID_PREVIEW_GROUP) { PaintGroup(d); return TRUE; }
    }
    if(m==WM_DRAWITEM&&((DRAWITEMSTRUCT*)l)->CtlID==ID_PREVIEW) {
        auto& d=*(DRAWITEMSTRUCT*)l;
        PaintBuffer buffer(d.hDC,d.rcItem); HDC dc=buffer.Get();
        FillRect(dc,&d.rcItem,panelBrush);
        PaintPie(dc,d.rcItem,editSector,editProfile>=0?&config.profiles[editProfile]:nullptr,true); return TRUE;
    }
    if(m==WM_PARENTNOTIFY&&LOWORD(w)==WM_LBUTTONDOWN) {
        POINT p{GET_X_LPARAM(l),GET_Y_LPARAM(l)}; RECT r; GetWindowRect(preview,&r); MapWindowPoints(nullptr,h,(POINT*)&r,2);
        if(PtInRect(&r,p)) {
            auto layout=LayoutCards(editProfile>=0?&config.profiles[editProfile]:nullptr);
            double scale=LayoutScale(layout,r);
            int s=Sector(p.x-(r.left+r.right)/2,p.y-(r.top+r.bottom)/2,layout.dead*scale);
            if(s>=0&&s!=editSector) { editSector=s; LoadSector(); InvalidateRect(preview,nullptr,FALSE); }
        }
    }
    if(m==WM_DESTROY) { Shell_NotifyIconW(NIM_DELETE,&tray); if(hook) UnhookWindowsHookEx(hook); if(mouseHook) UnhookWindowsHookEx(mouseHook); hook=nullptr; mouseHook=nullptr; HidePie(); PostQuitMessage(0); return 0; }
    return DefWindowProcW(h,m,w,l);
}
int SelfTest() {
    int failures=0; auto check=[&](bool ok,const char* name) { if(!ok) { std::printf("FAIL: %s\n",name); ++failures; } };
    HWND host=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,L"STATIC",L"",WS_POPUP|WS_VISIBLE,-32000,-32000,200,100,nullptr,nullptr,instance,nullptr);
    HWND button=host?CreateWindowExW(0,L"BUTTON",L"Test",WS_CHILD|WS_VISIBLE|BS_OWNERDRAW,0,0,90,28,host,nullptr,instance,nullptr):nullptr;
    HWND edit=host?CreateWindowExW(0,L"EDIT",L"Test",WS_CHILD|WS_VISIBLE,0,35,90,26,host,nullptr,instance,nullptr):nullptr;
    check(host&&button&&edit,"create hover test controls");
    if(button&&edit) {
        SetWindowSubclass(button,SkinControl,3,0); SetWindowSubclass(edit,SkinControl,4,0);
        ValidateRect(button,nullptr); SendMessageW(button,WM_MOUSEMOVE,0,MAKELPARAM(10,10));
        check(GetPropW(button,L"PieMenu.Hover")&&GetUpdateRect(button,nullptr,FALSE),"button repaints on hover entry");
        ValidateRect(button,nullptr);
        for(int i=0;i<100;i++) SendMessageW(button,WM_MOUSEMOVE,0,MAKELPARAM(10+i%40,10));
        check(!GetUpdateRect(button,nullptr,FALSE),"moving within button does not trigger repaint");
        SendMessageW(button,WM_MOUSELEAVE,0,0);
        check(!GetPropW(button,L"PieMenu.Hover")&&GetUpdateRect(button,nullptr,FALSE),"button repaints on hover exit");
        ValidateRect(edit,nullptr);
        for(int i=0;i<100;i++) SendMessageW(edit,WM_MOUSEMOVE,0,MAKELPARAM(10+i%40,10));
        check(!GetUpdateRect(edit,nullptr,FALSE),"moving over an edit field does not trigger repaint");
    }
    if(host) DestroyWindow(host);
    Defaults();
    check(config.profiles.size()==1&&config.profiles[0].global&&config.profiles[0].name==L"Global","only Global is included by default");
    check(config.trigger==MOUSE_BACK&&Settings{}.trigger==MOUSE_BACK,"Mouse 4 is the default trigger");
    Settings initial=config; bool separated=true,contained=true,directions=true,clearCenter=true,exactRadius=true;
    for(int font:{9,14,28}) for(int radius:{60,80,100,120,140,150,170,400}) for(int dead:{15,36,90}) {
        config.font=font; config.radius=radius; config.dead=dead;
        auto layout=LayoutCards(&config.profiles[0]);
        for(size_t i=0;i<layout.cards.size();i++) {
            const auto& a=layout.cards[i];
            contained=contained&&std::abs(a.x)+a.width/2<layout.half&&std::abs(a.y)+a.height/2<layout.half;
            directions=directions&&Sector(a.x,a.y,layout.dead)==(int)i;
            double angle=(double)i*PI/4-PI/2;
            double expectedY=radius*std::sin(angle)*(i%2==1?0.8:1.0);
            exactRadius=exactRadius&&std::abs(a.x-radius*std::cos(angle))<.001&&std::abs(a.y-expectedY)<.001;
            double dx=std::max(0.0,std::abs(a.x)-a.width/2),dy=std::max(0.0,std::abs(a.y)-a.height/2);
            if(radius>=300) clearCenter=clearCenter&&dx*dx+dy*dy>std::pow(layout.dead+4*layout.compact,2);
            for(size_t j=i+1;j<layout.cards.size();j++) {
                const auto& b=layout.cards[j];
                if(radius>=300) separated=separated&&(std::abs(a.x-b.x)>(a.width+b.width)/2||std::abs(a.y-b.y)>(a.height+b.height)/2);
            }
        }
    }
    check(separated,"cards do not overlap with sufficient radius"); check(contained,"cards fit overlay bounds");
    check(directions,"card centers match gesture sectors"); check(clearCenter,"cancel ring remains clear"); config=initial;
    check(exactRadius,"radius positions cards with symmetric diagonal visual offset");
    bool smaller=true; double previous=0,previewPrevious=0; RECT previewRect{0,0,300,300};
    for(int radius:{60,80,100,120,140,150}) {
        config.radius=radius; auto layout=LayoutCards(&config.profiles[0]);
        double shown=layout.half*LayoutScale(layout,previewRect);
        smaller=smaller&&layout.half>previous&&std::abs(shown-150)<.001;
        previous=layout.half; previewPrevious=shown;
    }
    check(smaller,"preview fits its bounds across radius settings"); config=initial;
    config.radius=60; auto compactLayout=LayoutCards(&config.profiles[0]);
    config.radius=200; auto largeLayout=LayoutCards(&config.profiles[0]);
    check(compactLayout.font==largeLayout.font&&compactLayout.cards[0].width==largeLayout.cards[0].width&&compactLayout.cards[0].height==largeLayout.cards[0].height,"radius does not change card or text size");
    config.font=28; auto largerText=LayoutCards(&config.profiles[0]);
    check(largerText.font>largeLayout.font&&largerText.cards[0].width>largeLayout.cards[0].width&&largerText.cards[0].height>largeLayout.cards[0].height,"text size changes card dimensions"); config=initial;
    check(Sector(0,0,36)==-1,"center"); check(Sector(0,-100,36)==0,"north"); check(Sector(100,0,36)==2,"east");
    check(Sector(0,10000,36)==4,"unbounded south"); check(Sector(-100,-100,36)==7,"northwest");
    std::vector<WORD> keys; check(Shortcut(L"Ctrl+Shift+N",keys)&&keys.size()==3,"shortcut"); check(!Shortcut(L"Ctrl+",keys),"trailing plus");
    check(!Shortcut(L"F25",keys),"invalid F key"); check(!Shortcut(L"F3oops",keys),"invalid suffix"); check(!Shortcut(L"A+B",keys),"modifier order");
    INPUT extended=Key(0x129,false,true); check(extended.ki.wScan==0x29&&(extended.ki.dwFlags&KEYEVENTF_EXTENDEDKEY),"extended trigger scan code");
    Profile p; p.exe=L"EXPLORER.EXE"; p.title=L"Документы";
    check(Matches(p,L"explorer.exe",L"Мои документы"),"case insensitive match"); check(!Matches(p,L"blender.exe",L"Документы"),"both rules required");
    config.profiles={p}; Profile generic; generic.exe=L"explorer.exe"; config.profiles.insert(config.profiles.begin(),generic);
    check(Match(L"explorer.exe",L"Документы")==1,"specific title priority"); config.profiles[0].excluded=true;
    check(Match(L"explorer.exe",L"Документы")==-2,"exclusion priority");
    EnsureGlobal(config);
    check(Match(L"notepad.exe",L"Untitled")==2,"global fallback");
    config.profiles[2].excluded=true;
    check(Match(L"notepad.exe",L"Untitled")==-2,"disabled Global suppresses the fallback");
    check(Match(L"explorer.exe",L"Documents")==-2,"exclusion beats global");
    config.profiles[0].excluded=false;
    check(Match(L"explorer.exe",L"Documents")==0,"application beats global");
    config.profiles[2].actions[0]={L"Global copy",1,L"Ctrl+C"};
    wchar_t dir[MAX_PATH],name[MAX_PATH]; GetTempPathW(MAX_PATH,dir); GetTempFileNameW(dir,L"pie",0,name);
    config.profiles[0].name=L"Кириллица"; config.profiles[0].actions[2]={L"Тест",1,L"Ctrl+S"};
    config.trigger=0x129; check(Save(name),"save"); Settings loaded=Load(name);
    check(loaded.profiles.size()==3&&loaded.profiles[0].name==L"Кириллица"&&loaded.profiles[0].actions[2].value==L"Ctrl+S","unicode roundtrip");
    check(loaded.profiles.back().global&&loaded.profiles.back().excluded&&loaded.profiles.back().actions[0].value==L"Ctrl+C","global persistence");
    check(loaded.trigger==0x129,"trigger roundtrip");
    WritePrivateProfileStringW(L"General",L"Trigger",nullptr,name);
    check(Load(name).trigger==MOUSE_BACK,"missing trigger defaults to Mouse 4");
    WritePrivateProfileStringW(L"General",L"Trigger",L"512",name);
    check(Load(name).trigger==MOUSE_BACK,"invalid trigger defaults to Mouse 4");
    check(ValidTrigger(MOUSE_BACK)&&ValidTrigger(MOUSE_FORWARD)&&!ValidTrigger(0x200),"mouse trigger validation");
    check(SideButtonCode(WM_XBUTTONDOWN,MAKELONG(0,XBUTTON1))==MOUSE_BACK&&SideButtonCode(WM_XBUTTONUP,MAKELONG(0,XBUTTON2))==MOUSE_FORWARD,"side button decoding");
    check(SideButtonCode(WM_MOUSEWHEEL,MAKELONG(0,XBUTTON1))==-1,"wheel is not a side button");
    for(int button:{MOUSE_BACK,MOUSE_FORWARD}) {
        MSLLHOOKSTRUCT mouse{}; mouse.mouseData=MAKELONG(0,button==MOUSE_BACK?XBUTTON1:XBUTTON2);
        recording=true; captureRelease=-1;
        check(Mouse(HC_ACTION,WM_XBUTTONDOWN,(LPARAM)&mouse)==1&&config.trigger==button&&!recording,"record mouse side button");
        check(Mouse(HC_ACTION,WM_XBUTTONUP,(LPARAM)&mouse)==1&&captureRelease==-1,"suppress captured mouse release");
        INPUT down=MouseButton(button),up=MouseButton(button,true);
        check(down.type==INPUT_MOUSE&&down.mi.dwFlags==MOUSEEVENTF_XDOWN&&up.mi.dwFlags==MOUSEEVENTF_XUP&&down.mi.mouseData==HIWORD(mouse.mouseData)&&up.mi.dwExtraInfo==INPUT_TAG,"mouse tap replay events");
        check(Save(name)&&Load(name).trigger==button,"mouse trigger roundtrip");
    }
    KBDLLHOOKSTRUCT keyboard{}; keyboard.vkCode=VK_F1; keyboard.scanCode=0x3b; recording=true;
    check(Keyboard(HC_ACTION,WM_KEYDOWN,(LPARAM)&keyboard)==1&&config.trigger==0x3b&&!recording,"switch from mouse back to keyboard");
    check(Keyboard(HC_ACTION,WM_KEYUP,(LPARAM)&keyboard)==1&&captureRelease==-1,"suppress captured keyboard release");
    check(TriggerName(MOUSE_BACK)==L"Mouse 4 (Back)"&&TriggerName(MOUSE_FORWARD)==L"Mouse 5 (Forward)","English mouse trigger names");
    check(EnglishDefault(L"\u041f\u0440\u043e\u0432\u043e\u0434\u043d\u0438\u043a")==L"File Explorer","translate saved default labels");
    Defaults(); editProfile=0; editSector=0;
    mainWindow=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,L"STATIC",L"",WS_POPUP|WS_VISIBLE,-32000,-32000,716,714+TAB_HEIGHT,nullptr,nullptr,instance,nullptr);
    SetWindowSubclass(mainWindow,[](HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR)->LRESULT {
        if(m==WM_COMMAND) return MainProc(h,m,w,l);
        return DefSubclassProc(h,m,w,l);
    },99,0);
    CreateEditor();
    HDC fontDc=GetDC(mainWindow); auto oldFont=SelectObject(fontDc,uiFont);
    wchar_t actualFace[LF_FACESIZE]{}; GetTextFaceW(fontDc,LF_FACESIZE,actualFace);
    check(wcscmp(actualFace,UI_FONT_FACE)==0,"bundled Roboto Flex is used without system installation");
    LOGFONTW semibold{}; GetObjectW(uiFont,sizeof(semibold),&semibold); semibold.lfWeight=FW_SEMIBOLD;
    HFONT headingFont=CreateFontIndirectW(&semibold); SelectObject(fontDc,headingFont);
    GetTextFaceW(fontDc,LF_FACESIZE,actualFace);
    check(wcscmp(actualFace,UI_FONT_FACE)==0,"group headings use Roboto Flex");
    SelectObject(fontDc,oldFont); DeleteObject(headingFont); ReleaseDC(mainWindow,fontDc);
    check(!IsWindowVisible(labelEdit),"card name editor initially hidden");
    for(int id:{ID_IMPORT,ID_EXPORT}) {
        HWND button=GetDlgItem(mainWindow,id);
        RECT bounds{}; GetClientRect(button,&bounds);
        auto label=Text(button);
        HDC dc=GetDC(button);
        auto oldFont=SelectObject(dc,uiFont);
        SIZE extent{}; GetTextExtentPoint32W(dc,label.c_str(),(int)label.size(),&extent);
        SelectObject(dc,oldFont); ReleaseDC(button,dc);
        check(extent.cx+MulDiv(33,GetDpiForWindow(button),96)<=bounds.right,
            "import and export buttons fit their full labels and icons");
    }
    bool selectAll=true,alignmentCorrect=true;
    for(HWND field:{nameEdit,exeEdit,titleEdit,valueEdit,delayEdit,radiusEdit,deadEdit,fontEdit,labelEdit}) {
        SendMessageW(field,EM_SETSEL,0,0);
        SendMessageW(field,WM_CHAR,1,0);
        DWORD first=0,last=0; SendMessageW(field,EM_GETSEL,(WPARAM)&first,(LPARAM)&last);
        selectAll=selectAll&&first==0&&last==(DWORD)GetWindowTextLengthW(field);
        bool numeric=field==delayEdit||field==radiusEdit||field==deadEdit||field==fontEdit;
        alignmentCorrect=alignmentCorrect&&(GetWindowLongPtrW(field,GWL_STYLE)&(ES_RIGHT|ES_CENTER))==(numeric?ES_CENTER:ES_LEFT);
    }
    check(selectAll,"Ctrl+A selects all text including inline card names");
    check(alignmentCorrect,"numeric fields are centered and text fields are left aligned");
    bool insetFields=true;
    for(HWND field:{nameEdit,exeEdit,titleEdit,valueEdit,delayEdit,radiusEdit,deadEdit,fontEdit}) {
        HWND frame=(HWND)GetPropW(field,L"PieMenu.EditFrame");
        RECT outer{},inner{};
        insetFields=insetFields&&frame
            &&GetWindowRect(frame,&outer)&&GetWindowRect(field,&inner)
            &&outer.left<inner.left&&outer.top<inner.top&&outer.right>inner.right&&outer.bottom>inner.bottom;
    }
    check(insetFields,"native editors stay inside the painted field frames");
    // Render the actual frame and verify the corner shows the panel while the center is filled.
    HWND frame=(HWND)GetPropW(valueEdit,L"PieMenu.EditFrame");
    HDC screen=GetDC(nullptr);
    HDC frameDc=CreateCompatibleDC(screen);
    RECT frameBounds{}; GetClientRect(frame,&frameBounds);
    HBITMAP frameBitmap=CreateCompatibleBitmap(screen,frameBounds.right,frameBounds.bottom);
    auto oldBitmap=SelectObject(frameDc,frameBitmap);
    SendMessageW(frame,WM_PRINTCLIENT,(WPARAM)frameDc,PRF_CLIENT);
    check(GetPixel(frameDc,0,0)==UI_PANEL
        &&GetPixel(frameDc,frameBounds.right/2,frameBounds.bottom/2)==UI_FIELD,
        "painted edit frame has a rounded corner and solid interior");
    SelectObject(frameDc,oldBitmap); DeleteObject(frameBitmap); DeleteDC(frameDc); ReleaseDC(nullptr,screen);
    loading=true; wstring previousValue=Text(valueEdit);
    SetText(valueEdit,L"C:\\Users\\example\\Documents\\a-very-long-directory-name\\another-directory\\application.exe");
    RECT valueBounds; GetClientRect(valueEdit,&valueBounds);
    LRESULT firstChar=SendMessageW(valueEdit,EM_POSFROMCHAR,0,0);
    check(GET_X_LPARAM(firstChar)>=0&&GET_X_LPARAM(firstChar)<valueBounds.right,"long path shows its beginning after loading");
    SetText(valueEdit,previousValue); loading=false;
    HWND saveButton=GetDlgItem(mainWindow,IDCANCEL); RECT saveBounds; GetClientRect(saveButton,&saveBounds);
    HDC saveDc=GetDC(saveButton); auto saveFont=SelectObject(saveDc,uiFont); SIZE saveText{};
    GetTextExtentPoint32W(saveDc,L"Save",4,&saveText); SelectObject(saveDc,saveFont); ReleaseDC(saveButton,saveDc);
    check(Text(saveButton)==L"Save"&&saveBounds.right==MulDiv(88,GetDpiForWindow(mainWindow),96)&&saveText.cx+MulDiv(45,GetDpiForWindow(mainWindow),96)<=saveBounds.right,"compact Save button fits its icon and label");
    SendMessageW(autoBox,BM_SETCHECK,BST_UNCHECKED,0);
    SendMessageW(autoBox,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(5,14));
    SendMessageW(autoBox,WM_LBUTTONUP,0,MAKELPARAM(5,14));
    check(SendMessageW(autoBox,BM_GETCHECK,0,0)==BST_CHECKED,"checkbox square toggles once");
    SendMessageW(autoBox,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(45,14));
    SendMessageW(autoBox,WM_LBUTTONUP,0,MAKELPARAM(45,14));
    check(SendMessageW(autoBox,BM_GETCHECK,0,0)==BST_UNCHECKED,"checkbox caption toggles once");
    HICON resourceIcon=(HICON)LoadImageW(instance,MAKEINTRESOURCEW(101),IMAGE_ICON,32,32,LR_DEFAULTCOLOR);
    check(resourceIcon!=nullptr,"executable includes desktop icon"); if(resourceIcon) DestroyIcon(resourceIcon);

    // Selection changes redraw once; repeated clicks keep the existing frame.
    RECT previewScreen; GetWindowRect(preview,&previewScreen);
    MapWindowPoints(nullptr,mainWindow,(POINT*)&previewScreen,2);
    auto clickLayout=LayoutCards(&config.profiles[editProfile]);
    double clickScale=LayoutScale(clickLayout,previewScreen);
    int clickX=(int)((previewScreen.left+previewScreen.right)/2+clickLayout.cards[2].x*clickScale);
    int clickY=(int)((previewScreen.top+previewScreen.bottom)/2+clickLayout.cards[2].y*clickScale);
    ValidateRect(preview,nullptr);
    MainProc(mainWindow,WM_PARENTNOTIFY,WM_LBUTTONDOWN,MAKELPARAM(clickX,clickY));
    check(editSector==2&&GetUpdateRect(preview,nullptr,FALSE),"clicking another preview item updates selection");
    ValidateRect(preview,nullptr);
    MainProc(mainWindow,WM_PARENTNOTIFY,WM_LBUTTONDOWN,MAKELPARAM(clickX,clickY));
    check(!GetUpdateRect(preview,nullptr,FALSE),"clicking the selected preview item does not repaint");
    HDC eraseDc=GetDC(preview);
    check(SendMessageW(preview,WM_ERASEBKGND,(WPARAM)eraseDc,0)==1,"preview skips separate background erasure");
    ReleaseDC(preview,eraseDc);
    editSector=0; LoadSector();
    RECT previewBounds; GetClientRect(preview,&previewBounds);
    auto editLayout=LayoutCards(&config.profiles[editProfile]);
    double editScale=LayoutScale(editLayout,previewBounds);
    int cardX=(previewBounds.left+previewBounds.right)/2;
    int cardY=(int)((previewBounds.top+previewBounds.bottom)/2+editLayout.cards[0].y*editScale);
    SendMessageW(preview,WM_LBUTTONDBLCLK,MK_LBUTTON,MAKELPARAM(cardX,cardY));
    check(IsWindowVisible(labelEdit)&&editSector==0,"double click opens correct card name");
    RECT editBox; GetWindowRect(labelEdit,&editBox); MapWindowPoints(nullptr,preview,(POINT*)&editBox,2);
    const auto& editedCard=editLayout.cards[0];
    check(editBox.left>=cardX-editedCard.width*editScale/2-1&&editBox.right<=cardX+editedCard.width*editScale/2+1&&editBox.top>=cardY-editedCard.height*editScale/2-1&&editBox.bottom<=cardY+editedCard.height*editScale/2+1,"rename field stays inside card");
    SetWindowTextW(labelEdit,L"Edited card");
    check(config.profiles[editProfile].actions[0].label==L"Edited card","inline name updates selected action");
    SendMessageW(labelEdit,WM_KEYDOWN,VK_ESCAPE,0);
    check(!IsWindowVisible(labelEdit)&&config.profiles[editProfile].actions[0].label==L"Explorer","escape restores original card name");
    SendMessageW(preview,WM_LBUTTONDBLCLK,MK_LBUTTON,MAKELPARAM(cardX,cardY));
    SetWindowTextW(labelEdit,L"Saved card"); SendMessageW(labelEdit,WM_KEYDOWN,VK_RETURN,0);
    check(!IsWindowVisible(labelEdit)&&config.profiles[editProfile].actions[0].label==L"Saved card","enter keeps card name");
    auto answerDialog=[](UINT command) {
        UINT_PTR timer=SetTimer(mainWindow,command,10,[](HWND owner,UINT,UINT_PTR command,DWORD) {
            HWND dialog=GetWindow(owner,GW_ENABLEDPOPUP);
            if(dialog&&dialog!=owner) PostMessageW(dialog,WM_COMMAND,MAKEWPARAM(command,BN_CLICKED),0);
        });
        if(!timer) return false;
        bool confirmed=ConfirmDeleteTab(mainWindow);
        KillTimer(mainWindow,timer);
        return confirmed;
    };
    check(!answerDialog(IDCANCEL)&&answerDialog(IDYES),"custom tab deletion dialog supports Cancel and Delete");
    MainProc(mainWindow,WM_COMMAND,MAKEWPARAM(ID_MENU_PLUS,BN_CLICKED),(LPARAM)addMenuButton);
    check(menus.size()==2&&editMenu==1&&config.trigger==0&&config.profiles.size()==1
        &&config.profiles[0].global&&config.profiles[0].actions[0].value.empty(),"plus adds an independent unassigned menu");
    config.trigger=MOUSE_FORWARD;
    config.profiles[0].actions[0]={L"Second menu",2,L"second"};
    SelectMenu(0);
    check(config.trigger==MOUSE_BACK&&FindMenu(MOUSE_BACK)==0&&FindMenu(MOUSE_FORWARD)==1
        &&config.profiles[0].actions[0].label==L"Saved card","switching tabs preserves both menus and their activation keys");
    SelectMenu(1);
    check(Save(name),"save all menus while the second tab is selected");
    LoadMenus(name);
    check(menus.size()==2&&FindMenu(MOUSE_BACK)==0&&FindMenu(MOUSE_FORWARD)==1
        &&MenuAt(1).profiles[0].actions[0].value==L"second"
        &&config.profiles[0].actions[0].label==L"Saved card","multiple menu triggers and actions survive reload");
    menus.resize(1);
    DestroyWindow(mainWindow); DeleteObject(uiFont); uiFont=nullptr; mainWindow=nullptr;
    config.profiles[0].actions[0]={L"File",3,L"C:\\example.txt"};
    config.profiles[0].actions[1]={L"App",4,L"example.exe"};
    config.profiles[0].actions[2]={L"URL",5,L"https://example.com"};
    check(Save(name),"save separate launch types"); auto launchSettings=Load(name);
    check(launchSettings.profiles[0].actions[0].kind==3&&launchSettings.profiles[0].actions[1].kind==4&&launchSettings.profiles[0].actions[2].kind==5,"separate launch types roundtrip");
    WritePrivateProfileStringW(L"General",L"ActionTypes",L"1",name);
    WritePrivateProfileStringW(L"Profile0.Action1",L"Kind",L"3",name);
    WritePrivateProfileStringW(L"Profile0.Action2",L"Kind",L"3",name);
    auto migrated=Load(name);
    check(migrated.profiles[0].actions[0].kind==3&&migrated.profiles[0].actions[1].kind==4&&migrated.profiles[0].actions[2].kind==5,"legacy launch actions migrate");
    DeleteFileW(name); std::printf("%d failures\n",failures); return failures?1:0;
}
int WINAPI wWinMain(HINSTANCE inst,HINSTANCE,LPWSTR args,int) {
    instance=inst;
    EmbeddedFont embeddedFont;
    if(!embeddedFont.Load(inst)) {
        MessageBoxW(nullptr,L"Could not load the bundled Roboto Flex font.",L"lk_PieMenu",MB_ICONERROR);
        return 1;
    }
    SetThreadUILanguage(MAKELANGID(LANG_ENGLISH,SUBLANG_ENGLISH_US));
    Gdiplus::GdiplusStartupInput graphicsInput;
    if(Gdiplus::GdiplusStartup(&graphicsToken,&graphicsInput,nullptr)!=Gdiplus::Ok) return 1;
    if(wcsstr(args,L"--self-test")) {
        darkBrush=CreateSolidBrush(UI_ROOT);
        panelBrush=CreateSolidBrush(UI_PANEL);
        int result=SelfTest();
        DeleteObject(panelBrush); DeleteObject(darkBrush);
        Gdiplus::GdiplusShutdown(graphicsToken);
        return result;
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HANDLE mutex=nullptr;
    for(int attempt=0;attempt<40;attempt++) {
        mutex=CreateMutexW(nullptr,FALSE,L"Local\\PieMenu.Desktop.v1");
        if(mutex&&GetLastError()!=ERROR_ALREADY_EXISTS) break;
        if(mutex) { CloseHandle(mutex); mutex=nullptr; }
        if(!wcsstr(args,L"--wait")) { HWND other=FindWindowW(L"PieMenu.Settings",nullptr); if(other) PostMessageW(other,OPEN_SETTINGS,0,0); return 0; }
        Sleep(100);
    }
    if(!mutex) return 1;
    wchar_t roaming[MAX_PATH]; if(FAILED(SHGetFolderPathW(nullptr,CSIDL_APPDATA,nullptr,0,roaming))) { CloseHandle(mutex); return 1; }
    wstring folder=wstring(roaming)+L"\\PieMenu"; CreateDirectoryW(folder.c_str(),nullptr); configPath=folder+L"\\settings.ini";
    if(GetFileAttributesW(configPath.c_str())==INVALID_FILE_ATTRIBUTES) { Defaults(); if(!Save(configPath)) { MessageBoxW(nullptr,L"Could not create the settings file.",L"PieMenu",MB_ICONERROR); CloseHandle(mutex); return 1; } }
    else LoadMenus(configPath);
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_STANDARD_CLASSES}; InitCommonControlsEx(&controls);
    darkBrush=CreateSolidBrush(UI_ROOT); panelBrush=CreateSolidBrush(UI_PANEL); fieldBrush=CreateSolidBrush(UI_FIELD); dropdownBrush=CreateSolidBrush(UI_DROPDOWN);
    appIcon=CreateAppIcon();
    WNDCLASSW wc{}; wc.hInstance=inst; wc.hCursor=LoadCursorW(nullptr,IDC_ARROW); wc.hIcon=appIcon; wc.lpszClassName=L"PieMenu.Settings"; wc.lpfnWndProc=MainProc; RegisterClassW(&wc);
    wc.lpszClassName=L"PieMenu.Overlay"; wc.lpfnWndProc=OverlayProc; RegisterClassW(&wc);
    int dpi=(int)GetDpiForSystem(); RECT size{0,0,MulDiv(716,dpi,96),MulDiv(714+TAB_HEIGHT,dpi,96)};
    DWORD windowStyle=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_VSCROLL|WS_CLIPCHILDREN;
    AdjustWindowRectExForDpi(&size,windowStyle,FALSE,0,dpi);
    RECT work; SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    mainWindow=CreateWindowExW(0,L"PieMenu.Settings",L"lk_PieMenu",windowStyle,work.left+10,work.top+10,size.right-size.left,std::min((int)(size.bottom-size.top),(int)(work.bottom-work.top)-20),nullptr,nullptr,inst,nullptr);
    if(!mainWindow) { CloseHandle(mutex); return 1; }
    BOOL dark=TRUE; DwmSetWindowAttribute(mainWindow,20,&dark,sizeof(dark));
    COLORREF caption=UI_ROOT,textColor=UI_TEXT; DwmSetWindowAttribute(mainWindow,35,&caption,sizeof(caption)); DwmSetWindowAttribute(mainWindow,36,&textColor,sizeof(textColor));
    overlay=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_TOPMOST|WS_EX_NOACTIVATE|WS_EX_TRANSPARENT,L"PieMenu.Overlay",L"",WS_POPUP,0,0,1,1,nullptr,nullptr,inst,nullptr);
    SetLayeredWindowAttributes(overlay,RGB(1,2,3),255,LWA_COLORKEY);
    CreateEditor(); taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated"); AddTray();
    hook=SetWindowsHookExW(WH_KEYBOARD_LL,Keyboard,inst,0);
    mouseHook=SetWindowsHookExW(WH_MOUSE_LL,Mouse,inst,0);
    if(!hook||!mouseHook) { MessageBoxW(mainWindow,L"Could not register the keyboard or mouse trigger.",L"PieMenu",MB_ICONERROR); DestroyWindow(mainWindow); }
    else if(!wcsstr(args,L"--background")) OpenEditor();
    MSG msg; while(GetMessageW(&msg,nullptr,0,0)>0) { if(!IsWindowVisible(mainWindow)||!IsDialogMessageW(mainWindow,&msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); } }
    if(IsWindow(overlay)) DestroyWindow(overlay); DeleteObject(uiFont); DeleteObject(darkBrush); DeleteObject(panelBrush); DeleteObject(fieldBrush); DeleteObject(dropdownBrush); DestroyIcon(appIcon); CloseHandle(mutex); Gdiplus::GdiplusShutdown(graphicsToken); return 0;
}
