

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")
#include <dcomp.h>
#include <wrl.h>
#include <wrl/client.h>
#include <shlwapi.h>
#include <shlobj.h>
#include <commdlg.h>
#include <urlmon.h>
#include <tlhelp32.h>
#include <wincrypt.h>
#include <string>
#include <string_view>
#include <vector>
#include <sstream>
#include <fstream>
#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <map>
#include <set>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include "career_save.h"
#include "wv2/WebView2.h"
#include "generated_settings_contract.h"
#include "iso_manifest.h"

using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Callback;
typedef HRESULT (WINAPI* CreateWebView2EnvironmentFn)(REFIID, PCWSTR, ICoreWebView2EnvironmentOptions*, ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*);

static const int WIN_W = 650, WIN_H = 446;
static int    g_w = WIN_W, g_h = WIN_H;
static UINT   g_dpi = 96;
static double g_zoom = 1.0;
static int    g_exit = 0;
static HWND       g_hwnd = nullptr;
static std::wstring g_dir, g_uiDir, g_gameDir, g_cacheDir, g_mclaExe, g_larecompExe, g_ini;
static bool g_larecompMode = false;
static ComPtr<ICoreWebView2Controller> g_controller;
static ComPtr<ICoreWebView2>           g_web;
static const wchar_t kOrigin[] = L"https://mcla.launcher/";
static const wchar_t kRuntimeUrl[] = L"https://go.microsoft.com/fwlink/p/?LinkId=2124703";
static const char kInstallVersion[] = "1.0.0-rc1";
static const char kLauncherVersion[] = "1.1.0-beta1";
static const wchar_t kEngineUrl[] = L"https://github.com/3bdull4h2008/MCLArecomp_native/releases/download/engine-v1/mcla.exe";
static const char kEngineSha256[] = "9abb0b72d5627edd6f982f49c5637a0ea25b18a50ef00be01f96c2cdd1869386";
struct EngineFile { const wchar_t* name; const wchar_t* url; const char* sha; };
static const EngineFile kEngineFiles[] = {
    { L"mcla.exe", kEngineUrl, kEngineSha256 },
    { L"SDL3.dll", L"https://github.com/3bdull4h2008/MCLArecomp_native/releases/download/engine-v1/SDL3.dll", "771b416c3cb61e1bc6ab6513f257ef85e908a051a1790d49f7381c89f7e5bd25" },
    { L"dxcompiler.dll", L"https://github.com/3bdull4h2008/MCLArecomp_native/releases/download/engine-v1/dxcompiler.dll", "1220478c87af97551d2342906c5a08d888ee9fa26f6f99b6072d674801f492d1" },
    { L"dxil.dll", L"https://github.com/3bdull4h2008/MCLArecomp_native/releases/download/engine-v1/dxil.dll", "e038a9755387fc396a9a5f393d292b9318cf6ac7e520e9283bbc3088c5f8ac93" },
};
static const wchar_t kReadyRel[] = L"\\cache\\mcla_ready.json";
static bool g_installMode = false;
static std::wstring g_installSource;
static std::wstring g_isoPath;
static bool g_windowDrag = true;
static std::string slurp(const std::wstring& p);
static void eval(const std::string& js);
static void cleanupDevFiles(const std::wstring& gameDir);
static bool resetKeymap();
static bool saveImportSelfTest(const std::wstring& root);
static std::wstring buildChildEnv();

// Headless pipeline precache contract (definitions live beside launchGame).
static const char kPrecacheFlag[] = "--precache-pipelines";
static const char kPrecacheContract[] = "MCLA-PSO-PRECACHE-CLI-v1";
enum class PrecacheState { Checking, Running, Done, Incomplete, Timeout, Unsupported, Missing, Failed, Busy };
struct PrecacheRun { bool spawned = false; bool timedOut = false; DWORD exitCode = 1; };
using PrecacheRunner = std::function<PrecacheRun(const std::wstring&, const std::wstring&, const std::wstring&, const std::wstring&, DWORD)>;
struct PrecacheReport {
    PrecacheState state = PrecacheState::Failed;
    bool launched = false;
    DWORD exitCode = 0;
    std::string detail;
};
static bool engineSupportsPrecache(const std::wstring& exe);
static PrecacheRun runEngineHeadless(const std::wstring& exe, const std::wstring& args,
                                     const std::wstring& cwd, const std::wstring& env, DWORD timeoutMs);
static PrecacheReport precachePipelinesBlocking(const std::wstring& exe, const std::wstring& cwd,
                                                const std::wstring& env, DWORD timeoutMs,
                                                const PrecacheRunner& runner);
static std::string precacheStatusJs(const PrecacheReport& r);
static void startPrecachePipelines();
static std::string normalizeLang(const std::string& v) {
    if (v == "ar" || v == "fr" || v == "es" || v == "de" || v == "it") return v;
    return "en";
}

static std::wstring dirOf(const std::wstring& p) {
    auto i = p.find_last_of(L"\\/");
    return i == std::wstring::npos ? L"" : p.substr(0, i);
}
static bool exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
static bool samePath(const std::wstring& a, const std::wstring& b) {
    wchar_t fa[MAX_PATH] = {}, fb[MAX_PATH] = {};
    if (!GetFullPathNameW(a.c_str(), MAX_PATH, fa, nullptr) ||
        !GetFullPathNameW(b.c_str(), MAX_PATH, fb, nullptr)) return false;
    return _wcsicmp(fa, fb) == 0;
}
static bool writeResource(HMODULE mod, int id, const std::wstring& path) {
    HRSRC r = FindResourceW(mod, MAKEINTRESOURCE(id), RT_RCDATA);
    if (!r) return false;
    HGLOBAL g = LoadResource(mod, r);
    if (!g) return false;
    DWORD size = SizeofResource(mod, r);
    void* data = LockResource(g);
    if (!data || !size) return false;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(h, data, size, &written, nullptr) && written == size;
    CloseHandle(h);
    return ok != FALSE;
}

static std::wstring ensureBundledResources(HMODULE mod) {
    wchar_t la[MAX_PATH];
    std::wstring base;
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", la, MAX_PATH))
        base = std::wstring(la) + L"\\MCLA_Launcher";
    else
        base = L"C:\\MCLA_Launcher";
    const std::wstring webview = base + L"\\WebView2";
    const std::wstring ui = webview + L"\\ui";
    SHCreateDirectoryExW(nullptr, (ui + L"\\fonts").c_str(), nullptr);
    writeResource(mod, 1, ui + L"\\index.html");
    writeResource(mod, 2, ui + L"\\launcher-bridge.js");
    writeResource(mod, 3, ui + L"\\launcher.schema.json");
    writeResource(mod, 4, ui + L"\\logo.png");
    writeResource(mod, 5, ui + L"\\fonts\\rajdhani-600.woff2");
    writeResource(mod, 6, ui + L"\\fonts\\rajdhani-700.woff2");
    writeResource(mod, 7, ui + L"\\fonts\\saira-600.woff2");
    writeResource(mod, 8, ui + L"\\fonts\\saira-700.woff2");
    writeResource(mod, 10, ui + L"\\fonts\\noto-sans-arabic-700.woff2");
    writeResource(mod, 11, ui + L"\\fonts\\OFL-NotoSansArabic.txt");
    writeResource(mod, 12, ui + L"\\fonts\\electrolize-regular.woff2");
    writeResource(mod, 13, ui + L"\\fonts\\aldrich-regular.woff2");
    writeResource(mod, 14, ui + L"\\fonts\\OFL-Electrolize.txt");
    writeResource(mod, 15, ui + L"\\fonts\\OFL-Aldrich.txt");
    writeResource(mod, 16, ui + L"\\larecomp-expr.js");
    writeResource(mod, 17, ui + L"\\larecomp-adapter.js");
    writeResource(mod, 9, webview + L"\\WebView2Loader.dll");
    return webview;
}

static std::string narrow(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0'); WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr); return s;
}
static std::wstring widen(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0'); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n); return w;
}

static std::string jesc(const std::string& s) {
    std::string o; for (char c : s) {
        switch (c) { case '"': o += "\\\""; break; case '\\': o += "\\\\"; break;
                     case '\n': o += "\\n"; break; case '\r': o += "\\r"; break;
                     default: if ((unsigned char)c < 0x20) { char b[8]; sprintf_s(b, "\\u%04x", c); o += b; } else o += c; }
    } return o;
}

static void wv2Fail(HRESULT hr) {
    wchar_t m[512];
    swprintf_s(m, L"The WebView2 Runtime could not be started (0x%08X).\nDownload it from:\n%s\n\nOpen the download page now?", (unsigned)hr, kRuntimeUrl);
    if (MessageBoxW(g_hwnd, m, L"MCLA Launcher", MB_YESNO | MB_ICONERROR) == IDYES)
        ShellExecuteW(nullptr, L"open", kRuntimeUrl, nullptr, nullptr, SW_SHOWNORMAL);
    g_exit = 1; PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
}

static std::string tomlUnquote(const std::string& v) {
    std::string o; for (size_t i = 1; i + 1 < v.size(); ++i) { if (v[i] == '\\' && i + 2 < v.size()) i++; o += v[i]; } return o;
}
static std::string tomlQuote(const std::string& v) {
    std::string o = "\""; for (char c : v) { if (c == '"' || c == '\\') o += '\\'; o += c; } return o + "\"";
}

static void parseTomlIntoMap(const std::wstring& path, std::map<std::string, std::string>& jsonMap) {
    std::ifstream f(path);
    if (!f.good()) return;
    std::string line;
    while (std::getline(f, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
        size_t s = line.find_first_not_of(" \t");
        if (s == std::string::npos || line[s] == '#' || line[s] == '[') continue;
        size_t eq = line.find('=', s); if (eq == std::string::npos) continue;
        std::string k = line.substr(s, eq - s);
        while (!k.empty() && (k.back() == ' ' || k.back() == '\t')) k.pop_back();
        std::string v = line.substr(eq + 1);
        size_t vs = v.find_first_not_of(" \t");
        if (vs == std::string::npos) v.clear(); else v.erase(0, vs);
        while (!v.empty() && (v.back() == ' ' || v.back() == '\t')) v.pop_back();
        bool quoted = v.size() >= 2 && v.front() == '"' && v.back() == '"';
        if (quoted) v = tomlUnquote(v);

        char* end = nullptr; double d = strtod(v.c_str(), &end);
        bool isNum = !quoted && !v.empty() && !isspace((unsigned char)v[0]) &&
                     v.find_first_of("xXnNiI") == std::string::npos && *end == 0 && std::isfinite(d);
        std::string valStr;
        if (isNum) { char b[40]; snprintf(b, sizeof b, "%.15g", d); valStr = b; }
        else if (!quoted && (v == "true" || v == "false")) valStr = v;
        else valStr = "\"" + jesc(v) + "\"";
        jsonMap[k] = valStr;
    }
}

static std::string tomlToJson(const std::wstring& gameDir = g_gameDir, const std::wstring& cacheDir = g_cacheDir, const std::wstring& iniPath = g_ini) {
    std::map<std::string, std::string> jsonMap;

    if (!gameDir.empty()) parseTomlIntoMap(gameDir + L"\\mcla.toml", jsonMap);
    if (!cacheDir.empty()) parseTomlIntoMap(cacheDir + L"\\mcla.toml", jsonMap);

    std::string winW, winH;
    if (!iniPath.empty() && exists(iniPath)) {
        std::vector<wchar_t> sec(32768);
        GetPrivateProfileSectionW(L"env", sec.data(), (DWORD)sec.size(), iniPath.c_str());
        for (wchar_t* p = sec.data(); *p; p += wcslen(p) + 1) {
            std::wstring we = p;
            size_t c = we.find(L" ;"); if (c != std::wstring::npos) we.resize(c);
            while (!we.empty() && (we.back() == L' ' || we.back() == L'\r')) we.pop_back();
            if (we.empty() || we[0] == L';') continue;
            size_t eq = we.find(L'='); if (eq == std::wstring::npos || eq == 0) continue;
            std::string k = narrow(we.substr(0, eq));
            std::string v = narrow(we.substr(eq + 1));
            while (!k.empty() && k.back() == ' ') k.pop_back();
            size_t vs = v.find_first_not_of(" \t");
            if (vs == std::string::npos) v.clear(); else v.erase(0, vs);

            if (k == "MCLA_WINDOW_W") winW = v;
            else if (k == "MCLA_WINDOW_H") winH = v;

            std::string cvar;
            for (const auto& m : kGeneratedEnvToCvarMap) {
                if (m.first == k) { cvar = m.second; break; }
            }
            if (cvar.empty() && k == "MCLA_ASPECT_RATIO") cvar = "mcla_aspect_ratio";

            char* end = nullptr; double d = strtod(v.c_str(), &end);
            bool isNum = !v.empty() && !isspace((unsigned char)v[0]) &&
                         v.find_first_of("xXnNiI") == std::string::npos && *end == 0 && std::isfinite(d);
            std::string valStr;
            if (isNum) { char b[40]; snprintf(b, sizeof b, "%.15g", d); valStr = b; }
            else if (v == "true" || v == "false") valStr = v;
            else valStr = "\"" + jesc(v) + "\"";

            if (jsonMap.find(k) == jsonMap.end()) jsonMap[k] = valStr;
            if (!cvar.empty() && jsonMap.find(cvar) == jsonMap.end()) jsonMap[cvar] = valStr;
            if (k == "MCLA_NO_RENDER_2STAGE" && !jsonMap.count("mcla_render_2stage"))
                jsonMap["mcla_render_2stage"] = v == "1" ? "false" : "true";
        }
        if (!winW.empty() && !winH.empty() && jsonMap.find("resolution_preset") == jsonMap.end()) {
            jsonMap["resolution_preset"] = "\"" + jesc(winW + "x" + winH) + "\"";
        }
        wchar_t resBuf[64] = {};
        GetPrivateProfileStringW(L"launcher", L"res", L"", resBuf, 64, iniPath.c_str());
        if (resBuf[0] && jsonMap.find("resolution_preset") == jsonMap.end()) {
            jsonMap["resolution_preset"] = "\"" + jesc(narrow(resBuf)) + "\"";
        }
    }
    if (jsonMap.find("display_mode") == jsonMap.end()) {
        auto it = jsonMap.find("fullscreen");
        if (it != jsonMap.end()) {
            const bool isFs = (it->second == "true" || it->second == "1");
            jsonMap["display_mode"] = isFs ? "\"fullscreen\"" : "\"windowed\"";
        }
    }

    std::string out = "{"; bool first = true;
    for (const auto& kv : jsonMap) {
        if (!first) out += ",";
        out += "\"" + jesc(kv.first) + "\":" + kv.second;
        first = false;
    }
    out += "}";
    return out;
}

struct JVal { enum T{STR,NUM,BOOL,OBJ,ARR,NUL} type=NUL; std::string s; std::vector<std::pair<std::string,JVal>> obj; };
static size_t jskip(const std::string& j,size_t i){ while(i<j.size()&&isspace((unsigned char)j[i]))i++; return i; }
static void putUtf8(std::string& o,unsigned c){
    if(c<0x80)o+=(char)c;
    else if(c<0x800){o+=(char)(0xC0|c>>6);o+=(char)(0x80|(c&63));}
    else if(c<0x10000){o+=(char)(0xE0|c>>12);o+=(char)(0x80|((c>>6)&63));o+=(char)(0x80|(c&63));}
    else{o+=(char)(0xF0|c>>18);o+=(char)(0x80|((c>>12)&63));o+=(char)(0x80|((c>>6)&63));o+=(char)(0x80|(c&63));}
}
static bool hex4(const std::string& j,size_t i,unsigned& v){
    if(i+4>j.size())return false; v=0;
    for(size_t k=0;k<4;k++){ char c=j[i+k]; v<<=4;
        if(c>='0'&&c<='9')v|=c-'0'; else if(c>='a'&&c<='f')v|=c-'a'+10; else if(c>='A'&&c<='F')v|=c-'A'+10; else return false; }
    return true;
}
static std::string jstr(const std::string& j,size_t& i){
    i++; std::string o;
    while(i<j.size()&&j[i]!='"'){
        if(j[i]!='\\'||i+1>=j.size()){ o+=j[i++]; continue; }
        char c=j[++i]; i++;
        switch(c){
        case 'n':o+='\n';break; case 'r':o+='\r';break; case 't':o+='\t';break; case 'b':o+='\b';break; case 'f':o+='\f';break;
        case 'u':{ unsigned u; if(!hex4(j,i,u))break; i+=4;
            if(u>=0xD800&&u<0xDC00&&i+6<=j.size()&&j[i]=='\\'&&j[i+1]=='u'){
                unsigned lo; if(hex4(j,i+2,lo)&&lo>=0xDC00&&lo<0xE000){u=0x10000+((u-0xD800)<<10)+(lo-0xDC00);i+=6;} }
            putUtf8(o,u);break; }
        default:o+=c; }
    }
    if(i<j.size())i++; return o;
}
static JVal jparse(const std::string& j,size_t& i,int depth=0){
    JVal v; i=jskip(j,i);
    if(i>=j.size()||depth>16)return v;
    if(j[i]=='"'){ v.type=JVal::STR; v.s=jstr(j,i); return v; }
    if(j[i]=='{'||j[i]=='['){
        bool isObj=j[i]=='{'; char close=isObj?'}':']';
        v.type=isObj?JVal::OBJ:JVal::ARR; i++;
        while(true){ i=jskip(j,i); if(i>=j.size()||j[i]==close){if(i<j.size())i++;break;}
            std::string key;
            if(isObj){
                if(j[i]!='"'){i++;continue;}
                key=jstr(j,i);
                i=jskip(j,i); if(i<j.size()&&j[i]==':')i++;
                if(key=="prompts")key="mcla_button_prompts";
                else if(key=="vibration")key="mcla_vibration";
                else if(key=="deadzone")key="mcla_left_stick_deadzone";
            }
            JVal val=jparse(j,i,depth+1);
            v.obj.push_back({key,val});
            i=jskip(j,i); if(i<j.size()&&j[i]==',')i++;
        }
        return v;
    }
    size_t st=i; while(i<j.size()&&j[i]!=','&&j[i]!='}'&&j[i]!=']'&&!isspace((unsigned char)j[i]))i++;
    if(i==st)i++;
    std::string tok=j.substr(st,i-st); v.s=tok;
    v.type=(tok=="true"||tok=="false")?JVal::BOOL:(tok=="null"?JVal::NUL:JVal::NUM);
    return v;
}
static const JVal* jget(const JVal& o,const char* k){
    if(o.type!=JVal::OBJ)return nullptr;
    for(auto& kv:o.obj) if(kv.first==k)return &kv.second;
    return nullptr;
}

static bool okKey(const std::string& k){
    if(k.empty())return false;
    for(char c:k) if(!isalnum((unsigned char)c)&&c!='_'&&c!='-'&&c!='.')return false;
    return true;
}
static bool badVal(const std::string& v){ return v.find_first_of(std::string("\n\r=\0",4))!=std::string::npos; }
static std::string tomlKeyOf(const std::string& line){
    size_t s=line.find_first_not_of(" \t"); if(s==std::string::npos||line[s]=='#'||line[s]=='[')return "";
    size_t eq=line.find('=',s); if(eq==std::string::npos)return "";
    std::string k=line.substr(s,eq-s); while(!k.empty()&&(k.back()==' '||k.back()=='\t'))k.pop_back();
    return k;
}

static bool writeFileAtomic(const std::wstring& path, const std::string& content) {
    const std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const BOOL ok = content.empty() ? TRUE : WriteFile(h, content.data(), (DWORD)content.size(), &written, nullptr);
    const BOOL flushed = ok ? FlushFileBuffers(h) : FALSE;
    CloseHandle(h);
    if (!ok || !flushed || written != (DWORD)content.size()) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}

static bool sha256OfFile(const std::wstring& path, std::string& hex) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    HCRYPTPROV prov = 0;
    if (!CryptAcquireContextW(&prov, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) { CloseHandle(h); return false; }
    HCRYPTHASH hash = 0;
    BOOL ok = CryptCreateHash(prov, CALG_SHA_256, 0, 0, &hash);
    BYTE buf[65536]; DWORD n = 0;
    while (ok && ReadFile(h, buf, sizeof buf, &n, nullptr) && n) ok = CryptHashData(hash, buf, n, 0);
    BYTE dig[32]; DWORD dl = sizeof dig;
    if (ok) ok = CryptGetHashParam(hash, HP_HASHVAL, dig, &dl, 0);
    if (hash) CryptDestroyHash(hash);
    if (prov) CryptReleaseContext(prov, 0);
    CloseHandle(h);
    if (!ok || dl != 32) return false;
    static const char* hx = "0123456789abcdef";
    char out[65];
    for (int i = 0; i < 32; ++i) { out[i * 2] = hx[dig[i] >> 4]; out[i * 2 + 1] = hx[dig[i] & 15]; }
    out[64] = 0; hex = out; return true;
}

struct HashCacheEntry {
    unsigned long long size = 0;
    FILETIME mtime{};
    std::string hash;
};
static std::map<std::wstring, HashCacheEntry> g_hashCache;

static bool fileStamp(const std::wstring& path, unsigned long long& size, FILETIME& mtime) {
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad) ||
        (fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return false;
    size = (static_cast<unsigned long long>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
    mtime = fad.ftLastWriteTime;
    return true;
}

// Repeated checkInstall() calls (settings writes) reuse a hash only while the
// file's size and last-write stamp are unchanged. Startup, launch, install and
// marker writes pass force=true and always rehash.
static bool sha256OfFileCached(const std::wstring& path, std::string& hex, bool force = false) {
    unsigned long long size = 0;
    FILETIME mtime{};
    if (!fileStamp(path, size, mtime)) { g_hashCache.erase(path); return false; }
    if (!force) {
        const auto it = g_hashCache.find(path);
        if (it != g_hashCache.end() && it->second.size == size &&
            CompareFileTime(&it->second.mtime, &mtime) == 0) {
            hex = it->second.hash;
            return true;
        }
    }
    if (!sha256OfFile(path, hex)) { g_hashCache.erase(path); return false; }
    HashCacheEntry entry;
    entry.size = size;
    entry.mtime = mtime;
    entry.hash = hex;
    g_hashCache[path] = entry;
    return true;
}

static void dirFingerprint(const std::wstring& dir, unsigned long long& count, unsigned long long& bytes,
                           bool excludeMods = false) {
    std::wstring pattern = dir + L"\\*";
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        if (excludeMods && !_wcsicmp(fd.cFileName, L"mods") &&
            (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        std::wstring p = dir + L"\\" + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) dirFingerprint(p, count, bytes);
        else { ++count; bytes += ((unsigned long long)fd.nFileSizeHigh << 32) | fd.nFileSizeLow; }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

struct InstallCheck {
    bool complete = false;
    bool markerValid = false;
    bool markerNeedsRefresh = false;
    std::string markerVersion;
    std::vector<std::string> missing;
    std::string hashesJson;
};

static bool engineFilePinned(const EngineFile& f) {
    // mcla.exe is recorded by its actual marker hash so local/dev builds remain
    // usable. The runtime DLLs must match the pinned release contract.
    return wcscmp(f.name, L"mcla.exe") != 0;
}

static InstallCheck checkInstallImpl(const std::wstring& gameDir, const std::wstring& uiDir,
                                     const EngineFile* engineFiles, size_t engineFileCount,
                                     bool forceHash) {
    InstallCheck r;
    (void)uiDir;
    std::string hashes = "{";
    size_t hashCount = 0;
    bool allFiles = true;
    std::map<std::string, std::string> actualHashes;
    for (size_t i = 0; i < engineFileCount; ++i) {
        const EngineFile& f = engineFiles[i];
        const std::string name = narrow(f.name);
        std::string hash;
        if (!sha256OfFileCached(gameDir + L"\\" + f.name, hash, forceHash)) {
            r.missing.push_back(name + " (missing)");
            allFiles = false;
            continue;
        }
        actualHashes[name] = hash;
        if (engineFilePinned(f) && hash != f.sha) {
            r.missing.push_back("hash mismatch: " + name);
            allFiles = false;
            continue;
        }
        if (hashCount++) hashes += ",";
        hashes += "\"" + name + "\":\"" + hash + "\"";
    }
    const DWORD configAttributes = GetFileAttributesW((gameDir + L"\\cache\\mcla.toml").c_str());
    if (configAttributes == INVALID_FILE_ATTRIBUTES || (configAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
        r.missing.push_back("cache/mcla.toml");
        allFiles = false;
    }
    const std::wstring dirs[] = { gameDir + L"\\game_data" };
    const char* dirNames[] = { "game_data" };
    for (size_t i = 0; i < 1; ++i) {
        unsigned long long n = 0, b = 0;
        dirFingerprint(dirs[i], n, b, true);
        if (!n) { r.missing.push_back(dirNames[i]); allFiles = false; }
        if (hashCount++) hashes += ",";
        hashes += "\"" + std::string(dirNames[i]) + "\":\"" + std::to_string(n) + ":" + std::to_string(b) + "\"";
    }
    hashes += "}";
    r.hashesJson = hashes;
    r.complete = allFiles;
    const std::wstring marker = gameDir + kReadyRel;
    if (!exists(marker)) { r.missing.push_back("cache/mcla_ready.json"); return r; }
    size_t p = 0; JVal root = jparse(slurp(marker), p);
    const JVal* v = jget(root, "version");
    const JVal* hs = jget(root, "hashes");
    if (!v || v->type != JVal::STR || v->s != kInstallVersion) { r.missing.push_back("version mismatch"); return r; }
    r.markerVersion = v->s;
    bool same = true;
    size_t hp = 0; JVal expected = jparse(hashes, hp);
    for (const auto& kv : expected.obj) {
        const JVal* got = hs ? jget(*hs, kv.first.c_str()) : nullptr;
        if (got && got->type == JVal::STR && got->s == kv.second.s) continue;
        // A pre-DLL marker (or a marker with a stale DLL hash) is repairable
        // only when the actual file still matches the pinned contract. The
        // marker alone never makes a dependency ready.
        const auto actual = actualHashes.find(kv.first);
        bool refreshable = false;
        if (actual != actualHashes.end() && kv.first != "mcla.exe") {
            for (size_t i = 0; i < engineFileCount; ++i) {
                if (narrow(engineFiles[i].name) == kv.first && engineFilePinned(engineFiles[i]) &&
                    actual->second == engineFiles[i].sha) {
                    refreshable = true;
                    break;
                }
            }
        }
        if (refreshable) {
            r.markerNeedsRefresh = true;
            continue;
        }
        if (got && got->type == JVal::STR && kv.first == "game_data" && jget(*hs, "cache/mcla.toml")) {
            unsigned long long files = 0, bytes = 0;
            dirFingerprint(gameDir + L"\\game_data", files, bytes);
            if (got->s == std::to_string(files) + ":" + std::to_string(bytes)) {
                r.markerNeedsRefresh = true;
                continue;
            }
        }
        same = false;
        r.missing.push_back("hash mismatch: " + kv.first);
    }
    r.markerValid = allFiles && same;
    return r;
}

static InstallCheck checkInstall(const std::wstring& gameDir, const std::wstring& uiDir, bool forceHash = false) {
    return checkInstallImpl(gameDir, uiDir, kEngineFiles, _countof(kEngineFiles), forceHash);
}

static bool writeReadyMarkerImpl(const std::wstring& gameDir, const std::wstring& uiDir,
                                 const EngineFile* engineFiles, size_t engineFileCount,
                                 bool forceHash = true) {
    InstallCheck c = checkInstallImpl(gameDir, uiDir, engineFiles, engineFileCount, forceHash);
    if (!c.complete) return false;
    char stamp[32]; time_t now = time(nullptr);
    std::tm tm{}; gmtime_s(&tm, &now);
    strftime(stamp, sizeof stamp, "%Y-%m-%dT%H:%M:%SZ", &tm);
    const std::string body = "{\"version\":\"" + std::string(kInstallVersion) + "\",\"created\":\"" + stamp + "\",\"hashes\":" + c.hashesJson + "}\r\n";
    return writeFileAtomic(gameDir + kReadyRel, body);
}

static bool writeReadyMarker(const std::wstring& gameDir, const std::wstring& uiDir, bool forceHash = true) {
    return writeReadyMarkerImpl(gameDir, uiDir, kEngineFiles, _countof(kEngineFiles), forceHash);
}

static bool adoptExistingInstall(const std::wstring& gameDir, const std::wstring& uiDir) {
    if (exists(gameDir + kReadyRel)) return false;
    for (const auto& entry : kMclaIsoManifest) {
        const std::string_view name = entry.name;
        if (name != "default.xex" && name != "xarchive_cache.rpf" && name != "xarchive_audlo.rpf" &&
            name != "xarchive_audio.rpf" && name != "xarchive_music.rpf") continue;
        const std::wstring path = gameDir + L"\\game_data\\" + widen(entry.name);
        WIN32_FILE_ATTRIBUTE_DATA file{};
        if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &file) ||
            (file.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return false;
        const auto size = (static_cast<unsigned long long>(file.nFileSizeHigh) << 32) | file.nFileSizeLow;
        if (size != static_cast<unsigned long long>(entry.size)) return false;
    }
    return writeReadyMarker(gameDir, uiDir);
}

static std::wstring larecompGameRoot(const std::wstring& exeDir);

static std::string installStatusJson(const std::wstring& gameDir, const std::wstring& uiDir, bool forceHash = true) {
    if (g_larecompMode) {
        const bool ready = !larecompGameRoot(dirOf(g_larecompExe)).empty();
        return std::string("{\"ready\":") + (ready ? "true" : "false") + ",\"complete\":" + (ready ? "true" : "false") +
               ",\"version\":\"" + kInstallVersion + "\",\"missing\":[" + (ready ? "" : "\"MCLA_Game_Files\"") + "]}";
    }
    InstallCheck c = checkInstall(gameDir, uiDir, forceHash);
    std::string s = "{\"ready\":" + std::string(c.markerValid ? "true" : "false") + ",\"complete\":" + std::string(c.complete ? "true" : "false") + ",\"version\":\"" + kInstallVersion + "\",\"missing\":[";
    for (size_t i = 0; i < c.missing.size(); ++i) { if (i) s += ","; s += "\"" + jesc(c.missing[i]) + "\""; }
    s += "]}";
    return s;
}

static bool copyTree(const std::wstring& from, const std::wstring& to, std::string& error, int& files) {
    std::wstring pattern = from + L"\\*";
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) { error = "source folder not found: " + narrow(from); return false; }
    CreateDirectoryW(to.c_str(), nullptr);
    bool ok = true;
    do {
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        std::wstring src = from + L"\\" + fd.cFileName, dst = to + L"\\" + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            ok = copyTree(src, dst, error, files);
        } else {
            if (!CopyFileW(src.c_str(), dst.c_str(), FALSE)) { error = "copy failed: " + narrow(src); ok = false; }
            else ++files;
        }
        if (!ok) break;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return ok;
}

static HRESULT downloadEngineAsset(const wchar_t* url, const wchar_t* destination) {
    return URLDownloadToFileW(nullptr, url, destination, 0, nullptr);
}

static bool ensureEngine(const std::wstring& gameDir, std::string& error,
                         HRESULT (*download)(const wchar_t*, const wchar_t*) = downloadEngineAsset) {
    std::vector<std::pair<std::wstring, std::wstring>> staged;
    const auto discardStaged = [&] {
        for (const auto& file : staged) DeleteFileW(file.first.c_str());
    };
    int done = 0;
    for (const auto& f : kEngineFiles) {
        const std::wstring target = gameDir + L"\\" + f.name;
        std::string hash;
        if (exists(target) && sha256OfFile(target, hash) && hash == f.sha) { ++done; continue; }
        const std::wstring tmp = target + L".download";
        DeleteFileW(tmp.c_str());
        staged.emplace_back(tmp, target);
        eval("if(window.MCLALauncherAPI&&window.MCLALauncherAPI.setInstallProgress){window.MCLALauncherAPI.setInstallProgress(" +
             std::to_string(10 + done * 15) + ",'copy')}");
        const HRESULT hr = download(f.url, tmp.c_str());
        if (FAILED(hr) || !exists(tmp)) {
            error = std::string("download failed: ") + narrow(f.name);
            discardStaged();
            return false;
        }
        hash.clear();
        if (!sha256OfFile(tmp, hash) || hash != f.sha) {
            error = std::string("hash mismatch: ") + narrow(f.name);
            discardStaged();
            return false;
        }
        ++done;
    }
    for (const auto& file : staged) {
        if (!MoveFileExW(file.first.c_str(), file.second.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            error = "install failed: " + narrow(std::filesystem::path(file.second).filename().wstring());
            discardStaged();
            return false;
        }
    }
    return true;
}

static bool verifyIsoLayout(HANDLE file, std::string& error) {
    const auto matchesAt = [&](long long offset, std::string_view expected) {
        LARGE_INTEGER position{};
        position.QuadPart = offset;
        char bytes[8]{};
        const DWORD size = static_cast<DWORD>(expected.size());
        DWORD read = 0;
        return SetFilePointerEx(file, position, nullptr, FILE_BEGIN) &&
            ReadFile(file, bytes, size, &read, nullptr) && read == size &&
            std::string_view(bytes, read) == expected;
    };
    if (!matchesAt(0x8001, "CD001")) { error = "not an ISO9660 image"; return false; }
    LARGE_INTEGER length{};
    if (!GetFileSizeEx(file, &length)) { error = "cannot read ISO size"; return false; }
    for (const auto& entry : kMclaIsoManifest) {
        if (entry.offset < 0 || entry.size <= 0 || entry.size > length.QuadPart ||
            entry.offset > length.QuadPart - entry.size) {
            error = std::string("ISO entry out of range: ") + entry.name;
            return false;
        }
        const std::string_view name = entry.name;
        std::string_view signature;
        if (name == "default.xex") signature = "XEX2";
        else if (name.size() >= 4 && name.substr(name.size() - 4) == ".rpf") signature = "RPF3";
        if (!signature.empty() && !matchesAt(entry.offset, signature)) {
            error = std::string("unexpected ISO entry signature: ") + entry.name;
            return false;
        }
    }
    return true;
}

static bool verifyIso(const std::wstring& iso, std::string& error) {
    HANDLE file = CreateFileW(iso.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) { error = "cannot open ISO"; return false; }
    const bool valid = verifyIsoLayout(file, error);
    CloseHandle(file);
    return valid;
}

using InstallProgress = std::function<void(long long done, long long total, const char* name)>;

static bool extractIsoFiles(const std::wstring& iso, const std::wstring& dataDir, std::string& error,
                            const InstallProgress& progress = nullptr) {
    long long total = 0, done = 0, lastReport = 0;
    for (int i = 0; i < kMclaIsoManifestCount; ++i) total += kMclaIsoManifest[i].size;
    HANDLE h = CreateFileW(iso.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { error = "cannot open ISO"; return false; }
    if (!verifyIsoLayout(h, error)) { CloseHandle(h); return false; }
    SHCreateDirectoryExW(nullptr, dataDir.c_str(), nullptr);
    bool ok = true;
    for (int i = 0; i < kMclaIsoManifestCount && ok; ++i) {
        const MclaIsoEntry& e = kMclaIsoManifest[i];
        LARGE_INTEGER pos{}; pos.QuadPart = e.offset;
        if (!SetFilePointerEx(h, pos, nullptr, FILE_BEGIN)) { error = std::string("seek failed: ") + e.name; ok = false; break; }
        std::wstring out = dataDir + L"\\" + widen(e.name);
        HANDLE o = CreateFileW(out.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (o == INVALID_HANDLE_VALUE) { error = std::string("cannot create: ") + e.name; ok = false; break; }
        char buf[64 * 1024];
        long long left = e.size;
        while (left > 0) {
            DWORD want = (DWORD)std::min<long long>(left, sizeof buf);
            DWORD r = 0, w = 0;
            if (!ReadFile(h, buf, want, &r, nullptr) || r == 0 || !WriteFile(o, buf, r, &w, nullptr) || w != r) { ok = false; break; }
            left -= r;
            done += r;
            if (progress && done - lastReport >= (32LL << 20)) { lastReport = done; progress(done, total, e.name); }
        }
        CloseHandle(o);
        if (!ok) { error = std::string("extract failed: ") + e.name; break; }
    }
    CloseHandle(h);
    return ok;
}

static bool extractIso(const std::wstring& iso, const std::wstring& gameDir, std::string& error) {
    if (!extractIsoFiles(iso, gameDir + L"\\game_data", error)) return false;
    SHCreateDirectoryExW(nullptr, (gameDir + L"\\cache").c_str(), nullptr);
    writeFileAtomic(gameDir + L"\\cache\\mcla.toml", "mcla_fps = 60\r\nresolution_scale = 1\r\nvsync = true\r\n");
    SHCreateDirectoryExW(nullptr, (gameDir + L"\\dxil_cache").c_str(), nullptr);
    SHCreateDirectoryExW(nullptr, (gameDir + L"\\game_data\\mods").c_str(), nullptr);
    return true;
}

static bool validateFolderRuntime(const std::wstring& src, const std::wstring& gameDir,
                                  const EngineFile* engineFiles, size_t engineFileCount,
                                  std::string& error) {
    for (size_t i = 0; i < engineFileCount; ++i) {
        const EngineFile& f = engineFiles[i];
        if (!engineFilePinned(f)) continue;
        const std::wstring source = src + L"\\" + f.name;
        const std::wstring target = gameDir + L"\\" + f.name;
        unsigned long long size = 0;
        FILETIME mtime{};
        const bool hasSource = fileStamp(source, size, mtime);
        const std::wstring& candidate = hasSource ? source : target;
        std::string hash;
        const std::string name = narrow(f.name);
        if (!sha256OfFileCached(candidate, hash, true)) {
            error = "missing runtime file: " + name +
                (hasSource ? " (source)" : " (source and destination)");
            return false;
        }
        if (hash != f.sha) {
            error = "hash mismatch: " + name + (hasSource ? " (source)" : " (destination)");
            return false;
        }
    }
    return true;
}

static bool runInstall(const std::wstring& src, const std::wstring& gameDir, const std::wstring& uiDir, std::string& error,
                       const EngineFile* engineFiles = kEngineFiles, size_t engineFileCount = _countof(kEngineFiles)) {
    if (!g_isoPath.empty()) {
        if (!verifyIso(g_isoPath, error)) return false;
        if (!ensureEngine(gameDir, error)) return false;
        if (!extractIso(g_isoPath, gameDir, error)) return false;
        if (!writeReadyMarkerImpl(gameDir, uiDir, engineFiles, engineFileCount)) { error = "verification failed; ready marker was not created"; return false; }
        cleanupDevFiles(gameDir);
        return true;
    }
    if (src.empty()) {
        if (!writeReadyMarkerImpl(gameDir, uiDir, engineFiles, engineFileCount)) { error = "game files are incomplete"; return false; }
        return true;
    }
    if (!exists(src)) { error = "install source folder not found"; return false; }
    // Validate every effective runtime DLL before creating or replacing anything.
    if (!validateFolderRuntime(src, gameDir, engineFiles, engineFileCount, error)) return false;
    const bool sameDir = samePath(src, gameDir);
    int files = 0;
    if (!sameDir) {
        std::error_code dirError;
        std::filesystem::create_directories(gameDir, dirError);
        if (dirError) { error = "cannot create game folder: " + dirError.message(); return false; }
        const std::wstring filesToCopy[] = { L"mcla.exe", L"mcla.toml" };
        for (const auto& f : filesToCopy) {
            const std::wstring source = src + L"\\" + f;
            const std::wstring target = gameDir + L"\\" + f;
            if (!samePath(source, target) && exists(source) && !CopyFileW(source.c_str(), target.c_str(), FALSE)) {
                error = "copy failed: " + narrow(f); return false;
            }
            ++files;
        }
        if (exists(src + L"\\cache\\mcla.toml")) {
            CreateDirectoryW((gameDir + L"\\cache").c_str(), nullptr);
            if (!samePath(src + L"\\cache\\mcla.toml", gameDir + L"\\cache\\mcla.toml") &&
                !CopyFileW((src + L"\\cache\\mcla.toml").c_str(), (gameDir + L"\\cache\\mcla.toml").c_str(), FALSE)) {
                error = "copy failed: cache/mcla.toml"; return false;
            }
            ++files;
        }
        // Reuse the pinned contract for the DLL copy list. Validation above
        // already accepted the source file or the retained destination.
        for (size_t i = 0; i < engineFileCount; ++i) {
            const EngineFile& f = engineFiles[i];
            if (!engineFilePinned(f)) continue;
            const std::wstring source = src + L"\\" + f.name;
            const std::wstring target = gameDir + L"\\" + f.name;
            unsigned long long size = 0;
            FILETIME mtime{};
            if (!fileStamp(source, size, mtime) || samePath(source, target)) continue;
            if (!CopyFileW(source.c_str(), target.c_str(), FALSE)) { error = "copy failed: " + narrow(f.name); return false; }
            ++files;
        }
        const std::wstring trees[] = { L"content", L"game_data", L"launcher\\ui" };
        const std::wstring dest[] = { gameDir + L"\\content", gameDir + L"\\game_data", uiDir };
        for (size_t i = 0; i < 3; ++i) {
            const std::wstring source = src + L"\\" + trees[i];
            if (!exists(source)) continue;
            std::filesystem::create_directories(dest[i], dirError);
            if (dirError) { error = "cannot create install folder: " + dirError.message(); return false; }
            if (!copyTree(source, dest[i], error, files)) return false;
        }
    }
    eval("if(window.MCLALauncherAPI&&window.MCLALauncherAPI.setInstallProgress){window.MCLALauncherAPI.setInstallProgress(100,'verify')}");
    if (!writeReadyMarkerImpl(gameDir, uiDir, engineFiles, engineFileCount)) { error = "verification failed; ready marker was not created"; return false; }
    cleanupDevFiles(gameDir);
    return true;
}

static bool writeIniEnv(const std::wstring& iniPath, const std::vector<std::pair<std::string, std::string>>& envSets) {
    std::vector<std::string> lines;
    if (exists(iniPath)) {
        std::ifstream in(iniPath);
        std::string l;
        while (std::getline(in, l)) {
            while (!l.empty() && (l.back() == '\r' || l.back() == ' ' || l.back() == '\t')) l.pop_back();
            lines.push_back(l);
        }
    }
    int envStart = -1;
    for (size_t i = 0; i < lines.size(); ++i) {
        std::string s = lines[i];
        size_t non = s.find_first_not_of(" \t");
        if (non != std::string::npos && _stricmp(s.substr(non).c_str(), "[env]") == 0) {
            if (envStart < 0) envStart = (int)i;
            else { lines.erase(lines.begin() + i); --i; }
        }
    }
    if (envStart < 0) {
        if (!lines.empty() && !lines.back().empty()) lines.push_back("");
        lines.push_back("[env]");
        envStart = (int)lines.size() - 1;
    }
    size_t envEnd = lines.size();
    for (size_t i = envStart + 1; i < lines.size(); ++i) {
        std::string s = lines[i];
        size_t non = s.find_first_not_of(" \t");
        if (non != std::string::npos && s[non] == '[') { envEnd = i; break; }
    }
    for (const auto& kv : envSets) {
        bool found = false;
        for (size_t i = envStart + 1; i < envEnd; ++i) {
            std::string s = lines[i];
            size_t non = s.find_first_not_of(" \t");
            if (non == std::string::npos || s[non] == ';' || s[non] == '#') continue;
            size_t eq = s.find('=', non);
            if (eq == std::string::npos) continue;
            std::string k = s.substr(non, eq - non);
            while (!k.empty() && (k.back() == ' ' || k.back() == '\t')) k.pop_back();
            if (_stricmp(k.c_str(), kv.first.c_str()) == 0) {
                lines[i] = kv.first + "=" + kv.second;
                found = true;
                break;
            }
        }
        if (!found) {
            lines.insert(lines.begin() + envEnd, kv.first + "=" + kv.second);
            envEnd++;
        }
    }
    std::string iniBuf;
    for (const auto& line : lines) { iniBuf += line; iniBuf += "\r\n"; }
    return writeFileAtomic(iniPath, iniBuf);
}

static bool writeToml(const JVal& root, const std::wstring& ini, const std::wstring& tomlPath) {
    if (root.type != JVal::OBJ) return false;
    std::wstring resolution;
    std::vector<std::pair<std::string, std::string>> sets, envSets;
    for (auto& sec : root.obj) {
        if (sec.second.type != JVal::OBJ) continue;
        for (auto& kv : sec.second.obj) {
            if (kv.second.type == JVal::OBJ || kv.second.type == JVal::ARR) continue;
            std::string val = kv.second.s;
            bool isStr = kv.second.type == JVal::STR;
            if (!isStr && val == "true") val = "1";
            else if (!isStr && val == "false") val = "0";
            if (kv.first == "mcla_adaptive_triggers" || kv.first == "graphics_preset" || kv.first == "control_preset") continue;
            if (kv.first == "mcla_fps") {
                if (val == "uncapped") val = "0";
                if (val.empty() || (val != "-1" && (val.size() > 3 || val.find_first_not_of("0123456789") != std::string::npos))) continue;
                isStr = false;
            }
            if (val == "null" || val.empty()) {
                static const std::map<std::string, std::string> defs = {
                    {"mcla_left_stick_deadzone","24"},{"mcla_right_stick_deadzone","24"},
                    {"mcla_script_pad_latch_ms","100"},{"mcla_dt_max","0.125"},
                    {"mcla_poll_spin_us","40"},{"mcla_poll_tail_us","400"},
                    {"mcla_pump_wake_pause_s","60"},{"mcla_pump_sleep_max_ms","-1"},
                    {"mcla_lod_scale","1"},{"MCLA_LOD_SCALE","1"},{"MCLA_FLOW_LOD","1"}
                };
                auto it = defs.find(kv.first);
                if (it == defs.end()) continue;
                val = it->second; isStr = false;
            }
            if (!okKey(kv.first) || badVal(val)) continue;

            if (sec.first == "_env") {
                std::string k = kv.first;
                if (k == "resolution_scale") k = "MCLA_RENDER_SCALE";
                else if (k == "vsync") k = "MCLA_VSYNC";
                if (kGeneratedEnvOk.count(k)) envSets.push_back({ k, val });
            } else {
                if (kv.first == "mcla_hud_scale") envSets.push_back({ "MCLA_HUD_SCALE", val });
                if (kv.first == "mcla_texture_cache_soft_mb") envSets.push_back({ "MCLA_TEXTURE_CACHE_SOFT_MB", val });
                if (kv.first == "mcla_texture_cache_hard_mb") envSets.push_back({ "MCLA_TEXTURE_CACHE_HARD_MB", val });
                if (kv.first == "mcla_render_2stage") envSets.push_back({ "MCLA_NO_RENDER_2STAGE", val == "1" ? "0" : "1" });
                if (kv.first == "mcla_ambient_occlusion") envSets.push_back({ "MCLA_AMBIENT_OCCLUSION", val });
                else if (kv.first == "mcla_shadows") envSets.push_back({ "MCLA_SHADOWS", val });
                else if (kv.first == "resolution_scale") envSets.push_back({ "MCLA_RENDER_SCALE", val });
                else if (kv.first == "vsync") envSets.push_back({ "MCLA_VSYNC", (val == "true" || val == "1") ? "1" : "0" });
                if (kv.first == "mcla_fps") {
                    std::string fval = val == "-1" ? "0" : val;
                    envSets.push_back({ "MCLA_FPS_CAP", fval });
                }
                if (kv.first == "display_mode") {
                    envSets.push_back({ "MCLA_DISPLAY_MODE", val });
                    sets.push_back({ "fullscreen", std::string("fullscreen = ") + (val == "windowed" ? "0" : "1") });
                }
                if (kv.first == "fullscreen") envSets.push_back({ "MCLA_DISPLAY_MODE", val == "1" ? "borderless_fullscreen" : "windowed" });
                if (kv.first == "mcla_aspect_ratio") envSets.push_back({ "MCLA_ASPECT_RATIO", val });
            }

            if (kv.first == "resolution_preset") {
                resolution = widen(val);
                continue;
            }
            std::string tomlKey = kv.first;
            if (tomlKey.rfind("MCLA_", 0) == 0 && tomlKey != "MCLA_SMALL_FS_SWAP") {
                continue;
            }
            sets.push_back({ tomlKey, tomlKey + " = " + (isStr ? tomlQuote(val) : val) });
        }
    }

    const auto saveStartupSettings = [&] {
        if (!envSets.empty() && !writeIniEnv(ini, envSets)) return false;
        return resolution.empty() || WritePrivateProfileStringW(L"launcher", L"res", resolution.c_str(), ini.c_str());
    };
    if (sets.empty()) return saveStartupSettings();
    std::ifstream in(tomlPath);
    std::vector<std::string> lines;
    std::string l;
    while (std::getline(in, l)) {
        while (!l.empty() && (l.back() == '\r' || l.back() == ' ' || l.back() == '\t')) l.pop_back();
        lines.push_back(l);
    }
    in.close();

    size_t hdr = 0;
    while (hdr < lines.size()) {
        size_t s = lines[hdr].find_first_not_of(" \t");
        if (s != std::string::npos && lines[hdr][s] == '[') break;
        hdr++;
    }
    for (auto& kv : sets) {
        bool found = false;
        for (size_t n = 0; n < hdr; ++n) {
            if (tomlKeyOf(lines[n]) == kv.first) {
                lines[n] = kv.second;
                found = true;
            }
        }
        if (!found) {
            lines.insert(lines.begin() + hdr, kv.second);
            hdr++;
        }
        lines.erase(std::remove_if(lines.begin() + hdr, lines.end(), [&](const std::string& line) {
            return tomlKeyOf(line) == kv.first;
        }), lines.end());
    }
    std::string tomlBuf;
    for (auto& line : lines) { tomlBuf += line; tomlBuf += "\r\n"; }
    return writeFileAtomic(tomlPath, tomlBuf) && saveStartupSettings();
}

static std::string slurp(const std::wstring& p){ std::ifstream f(p,std::ios::binary); std::stringstream ss; ss<<f.rdbuf(); return ss.str(); }
static size_t countOf(const std::string& h,const std::string& n){ size_t c=0,p=0; while((p=h.find(n,p))!=std::string::npos){c++;p+=n.size();} return c; }
static int selfTest(){
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH,tmp);
    std::wstring ini=std::wstring(tmp)+L"mcla_selftest.ini", toml=std::wstring(tmp)+L"mcla_selftest.toml";
    DeleteFileW(ini.c_str());
    { std::ofstream o(toml,std::ios::binary); o<<"a = 1\r\n[t]\r\nx = 2\r\n"; }
    const std::string js=R"({"display":{"name":"a\"b\\cé😀","fullscreen":true,"bad":"x=y","mcla_fps":120},"renderer":{"mcla_shadows":false,"mcla_ambient_occlusion":true},"_env":{"resolution_scale":2,"MCLA_EVIL":1,"vsync":false,"MCLA_SMALL_FS_SWAP":1,"MCLA_AUDIO_GAIN":1.2,"MCLA_FLOW_LOD":1.5,"MCLA_PROFILE_NAME":"TestTag"}})";
    for(int n=0;n<2;n++){ size_t i=0; JVal r=jparse(js,i); writeToml(r,ini,toml); }
    std::string a=slurp(ini), b=slurp(toml);
    if(countOf(a,"[env]")!=1)return 2;
    if(countOf(a,"MCLA_RENDER_SCALE=2")!=1||countOf(a,"MCLA_VSYNC=0")!=1||a.find("EVIL")!=std::string::npos)return 3;
    if(countOf(a,"MCLA_SMALL_FS_SWAP=1")!=1||countOf(a,"MCLA_AUDIO_GAIN=1.2")!=1||countOf(a,"MCLA_PROFILE_NAME=TestTag")!=1)return 8;
    if(countOf(a,"MCLA_FLOW_LOD=1.5")!=1)return 10;
    if(countOf(a,"MCLA_DISPLAY_MODE=borderless_fullscreen")!=1)return 4;
    if(countOf(a,"MCLA_FPS_CAP=120")!=1)return 11;
    if(countOf(a,"MCLA_AMBIENT_OCCLUSION=1")!=1||countOf(a,"MCLA_SHADOWS=0")!=1)return 14;
    if(countOf(b,"name = \"a\\\"b\\\\c\xC3\xA9\xF0\x9F\x98\x80\"")!=1)return 5;
    if(countOf(b,"fullscreen = 1")!=1||b.find("bad")!=std::string::npos)return 6;
    if(countOf(b,"mcla_fps = 120")!=1||countOf(b,"mcla_shadows = 0")!=1||countOf(b,"mcla_ambient_occlusion = 1")!=1)return 13;
    if(b.find("name = ")>b.find("[t]")||countOf(b,"[t]")!=1)return 7;
    DeleteFileW(ini.c_str()); DeleteFileW(toml.c_str());

    std::wstring gdir = std::wstring(tmp) + L"mcla_st_game", cdir = gdir + L"\\cache";
    CreateDirectoryW(gdir.c_str(), nullptr); CreateDirectoryW(cdir.c_str(), nullptr);
    { std::ofstream o(gdir + L"\\mcla.toml", std::ios::binary); o << "mcla_fps = 90\r\nresolution_scale = 1\r\nvsync = false\r\n"; }
    { std::ofstream o(cdir + L"\\mcla.toml", std::ios::binary); o << "mcla_fps = 120\r\nmcla_aspect_ratio = \"21:9\"\r\nmcla_key_rt = \"W\"\r\n"; }
    std::string rb = tomlToJson(gdir, cdir, L"");
    DeleteFileW((cdir + L"\\mcla.toml").c_str()); DeleteFileW((gdir + L"\\mcla.toml").c_str());
    RemoveDirectoryW(cdir.c_str()); RemoveDirectoryW(gdir.c_str());
    if(rb.find("\"mcla_fps\":120")==std::string::npos) return 15;
    if(rb.find("\"resolution_scale\":1")==std::string::npos) return 16;
    if(rb.find("\"vsync\":false")==std::string::npos) return 17;
    if(rb.find("\"mcla_aspect_ratio\":\"21:9\"")==std::string::npos) return 18;
    if(rb.find("\"mcla_key_rt\":\"W\"")==std::string::npos) return 41;

    std::wstring rtIni = std::wstring(tmp) + L"mcla_rt.ini", rtDir = std::wstring(tmp) + L"mcla_rt_cache";
    CreateDirectoryW(rtDir.c_str(), nullptr);
    DeleteFileW(rtIni.c_str()); DeleteFileW((rtDir + L"\\mcla.toml").c_str());
    const std::string rtJs = R"({"display":{"display_mode":"borderless_fullscreen","resolution_scale":2,"vsync":false,"mcla_aspect_ratio":"32:9","mcla_fps":120},"renderer":{"mcla_shadows":true,"mcla_ambient_occlusion":false},"input":{"mcla_kb_control_style":"stick","mcla_key_throttle":"W","mcla_key_handbrake":"Space","mcla_key_rt":"O","mcla_key_ry_up":"Numpad8"},"profile":{"mcla_profile_name":"Racer"},"_env":{"resolution_preset":"3440x1440","MCLA_WINDOW_W":"3440","MCLA_WINDOW_H":"1440","MCLA_HUD_SCALE":1.25,"MCLA_HDR":1}})";
    { size_t p = 0; JVal r = jparse(rtJs, p); writeToml(r, rtIni, rtDir + L"\\mcla.toml"); }
    std::string rtOut = tomlToJson(L"", rtDir, rtIni);
    DeleteFileW(rtIni.c_str()); DeleteFileW((rtDir + L"\\mcla.toml").c_str()); RemoveDirectoryW(rtDir.c_str());
    if(rtOut.find("\"display_mode\":\"borderless_fullscreen\"")==std::string::npos) return 19;
    if(rtOut.find("\"resolution_scale\":2")==std::string::npos) return 20;
    if(rtOut.find("\"vsync\":0")==std::string::npos) return 21;
    if(rtOut.find("\"mcla_aspect_ratio\":\"32:9\"")==std::string::npos) return 22;
    if(rtOut.find("\"mcla_fps\":120")==std::string::npos) return 23;
    if(rtOut.find("\"mcla_shadows\":1")==std::string::npos || rtOut.find("\"mcla_ambient_occlusion\":0")==std::string::npos) return 24;
    if(rtOut.find("\"mcla_key_throttle\":\"W\"")==std::string::npos || rtOut.find("\"mcla_key_rt\":\"O\"")==std::string::npos) return 25;
    if(rtOut.find("\"mcla_kb_control_style\":\"stick\"")==std::string::npos || rtOut.find("\"mcla_key_handbrake\":\"Space\"")==std::string::npos || rtOut.find("\"mcla_key_ry_up\":\"Numpad8\"")==std::string::npos) return 39;
    if(rtOut.find("\"mcla_profile_name\":\"Racer\"")==std::string::npos) return 26;
    if(rtOut.find("\"resolution_preset\":\"3440x1440\"")==std::string::npos) return 27;
    if(rtOut.find("\"MCLA_HUD_SCALE\":1.25")==std::string::npos || rtOut.find("\"MCLA_HDR\":1")==std::string::npos) return 28;

    wchar_t settingsTmp[MAX_PATH] = {};
    if (!GetTempFileNameW(tmp, L"MCL", 0, settingsTmp) || !DeleteFileW(settingsTmp) ||
        !CreateDirectoryW(settingsTmp, nullptr)) return 42;
    g_cacheDir = settingsTmp;
    g_ini = g_cacheDir + L"\\launcher.ini";
    const std::wstring settingsToml = g_cacheDir + L"\\mcla.toml";
    if (!writeFileAtomic(settingsToml, "mcla_fps = 60\r\n[legacy]\r\nmcla_fps = 90\r\n")) return 43;
    const auto saveTestSettings = [&](const char* json) {
        size_t pos = 0;
        return writeToml(jparse(json, pos), g_ini, settingsToml);
    };
    if (!saveTestSettings(R"({"game":{"mcla_fps":-1},"_env":{"MCLA_HDR":1,"MCLA_HUD_SCALE":1.25,"MCLA_NO_GAMMA_LUT":1}})")) return 44;
    const std::string stockToml = slurp(settingsToml);
    if (countOf(stockToml, "mcla_fps = -1") != 1 || countOf(stockToml, "mcla_fps = ") != 1) return 45;
    const std::wstring child = buildChildEnv();
    if (child.find(L"MCLA_FPS_CAP=0") == std::wstring::npos ||
        child.find(L"MCLA_HDR=1") == std::wstring::npos ||
        child.find(L"MCLA_HUD_SCALE=1.25") == std::wstring::npos ||
        child.find(L"MCLA_NO_GAMMA_LUT=1") == std::wstring::npos) return 46;
    if (!saveTestSettings(R"({"game":{"mcla_fps":"uncapped"}})") ||
        countOf(slurp(settingsToml), "mcla_fps = 0") != 1) return 47;
    if (!resetKeymap()) return 48;
    const std::string keys = slurp(settingsToml);
    if (countOf(keys, "mcla_key_") != 31 ||
        keys.find("mcla_key_b = \"Escape,Backspace\"") == std::string::npos ||
        keys.find("mcla_key_start = \"Tab,P\"") == std::string::npos) return 49;

    std::string downloadError;
    const std::wstring preserved = g_cacheDir + L"\\mcla.exe";
    if (!writeFileAtomic(preserved, "prior engine")) return 50;
    const auto networkFailure = [](const wchar_t*, const wchar_t*) -> HRESULT { return E_FAIL; };
    const auto mismatchedAsset = [](const wchar_t*, const wchar_t* file) -> HRESULT {
        return writeFileAtomic(file, "wrong engine") ? S_OK : E_FAIL;
    };
    if (ensureEngine(g_cacheDir, downloadError, networkFailure) || downloadError != "download failed: mcla.exe" ||
        ensureEngine(g_cacheDir, downloadError, mismatchedAsset) || downloadError != "hash mismatch: mcla.exe" ||
        slurp(preserved) != "prior engine" || exists(preserved + L".download")) return 51;
    if (!saveImportSelfTest(g_cacheDir + L"\\career-test")) return 52;
    DeleteFileW(preserved.c_str());
    DeleteFileW(settingsToml.c_str());
    DeleteFileW(g_ini.c_str());
    RemoveDirectoryW(g_cacheDir.c_str());
    g_ini.clear();
    g_cacheDir.clear();

    std::wstring mdir = std::wstring(tmp) + L"mcla_st_mods";
    CreateDirectoryW(mdir.c_str(), nullptr);
    CreateDirectoryW((mdir + L"\\alpha_mod").c_str(), nullptr);
    CreateDirectoryW((mdir + L"\\beta_mod").c_str(), nullptr);
    writeFileAtomic(mdir + L"\\modlist.txt", "#alpha_mod\r\nbeta_mod\r\n");
    std::string mj = slurp(mdir + L"\\modlist.txt");
    DeleteFileW((mdir + L"\\modlist.txt").c_str());
    RemoveDirectoryW((mdir + L"\\alpha_mod").c_str());
    RemoveDirectoryW((mdir + L"\\beta_mod").c_str());
    RemoveDirectoryW(mdir.c_str());
    if(mj != "#alpha_mod\r\nbeta_mod\r\n") return 29;
    if(!kGeneratedEnvOk.count("MCLA_HDR") || !kGeneratedChildEnvAllowlist.count("MCLA_NO_CMDBUF_CACHE")) return 30;

    // Headless pipeline precache contract: capability is a read-only scan of the
    // engine binary, and no legacy engine is ever launched to probe support.
    const std::wstring pdir = std::wstring(tmp) + L"mcla_st_precache";
    std::error_code precacheEc;
    std::filesystem::remove_all(pdir, precacheEc);
    std::filesystem::create_directories(pdir, precacheEc);
    std::string wideFlag, wideContract;
    for (const char* c = kPrecacheFlag; *c; ++c) { wideFlag += *c; wideFlag += '\0'; }
    for (const char* c = kPrecacheContract; *c; ++c) { wideContract += *c; wideContract += '\0'; }
    if (!writeFileAtomic(pdir + L"\\narrow.exe", std::string("MZ engine ") + kPrecacheFlag + " " + kPrecacheContract + " argv")) return 80;
    if (!writeFileAtomic(pdir + L"\\wide.exe", std::string("MZ engine ") + wideFlag + " " + wideContract + " argv")) return 81;
    if (!writeFileAtomic(pdir + L"\\legacy.exe", "MZ old engine --dump-cvars --gameplay")) return 82;
    if (!writeFileAtomic(pdir + L"\\half.exe", std::string("MZ engine ") + kPrecacheFlag + " argv")) return 83;
    std::string boundary(1024 * 1024 - 5, 'A');
    boundary += kPrecacheFlag;
    boundary += " tail ";
    boundary += kPrecacheContract;
    if (!writeFileAtomic(pdir + L"\\boundary.exe", boundary)) return 83;
    if (!engineSupportsPrecache(pdir + L"\\narrow.exe") ||
        !engineSupportsPrecache(pdir + L"\\wide.exe") ||
        !engineSupportsPrecache(pdir + L"\\boundary.exe")) return 84;
    if (engineSupportsPrecache(pdir + L"\\half.exe") ||
        engineSupportsPrecache(pdir + L"\\legacy.exe") ||
        engineSupportsPrecache(pdir + L"\\absent.exe")) return 85;

    int probes = 0;
    const auto probe = [&](const std::wstring&, const std::wstring&, const std::wstring&,
                           const std::wstring&, DWORD) -> PrecacheRun {
        ++probes;
        return { true, false, 0 };
    };
    const PrecacheReport legacy = precachePipelinesBlocking(pdir + L"\\legacy.exe", pdir, L"", 50, probe);
    if (legacy.state != PrecacheState::Unsupported || legacy.launched || probes != 0) return 86;

    std::wstring seenArgs;
    const auto runner = [&seenArgs](DWORD code, bool spawned, bool timedOut) {
        return [code, spawned, timedOut, &seenArgs](const std::wstring&, const std::wstring& args,
                                                    const std::wstring&, const std::wstring&, DWORD) -> PrecacheRun {
            seenArgs = args;
            return { spawned, timedOut, code };
        };
    };
    const std::wstring supported = pdir + L"\\narrow.exe";
    const PrecacheReport done = precachePipelinesBlocking(supported, pdir, L"", 50, runner(0, true, false));
    if (done.state != PrecacheState::Done || !done.launched || seenArgs != widen(kPrecacheFlag)) return 87;
    const PrecacheReport incomplete = precachePipelinesBlocking(supported, pdir, L"", 50, runner(4, true, false));
    if (incomplete.state != PrecacheState::Incomplete || incomplete.exitCode != 4) return 88;
    const std::string statusJs = precacheStatusJs(incomplete);
    if (statusJs.find("state:'incomplete'") == std::string::npos ||
        statusJs.find("exitCode:4") == std::string::npos) return 89;
    if (precachePipelinesBlocking(supported, pdir, L"", 50, runner(7, true, false)).state != PrecacheState::Failed) return 90;
    if (precachePipelinesBlocking(supported, pdir, L"", 50, runner(1, true, true)).state != PrecacheState::Timeout) return 91;
    if (precachePipelinesBlocking(supported, pdir, L"", 50, runner(1, false, false)).state != PrecacheState::Failed) return 92;

    // Real hidden-process path with a benign system-binary fixture. The fixture
    // is a copy of where.exe plus the advertised flag; the game engine is never
    // started. This checks spawn, bounded wait and exit-code capture.
    const std::wstring fixtureExe = pdir + L"\\run_fixture.exe";
    if (!CopyFileW(L"C:\\Windows\\System32\\where.exe", fixtureExe.c_str(), FALSE)) return 93;
    { std::ofstream tail(fixtureExe, std::ios::binary | std::ios::app); tail << "\n" << kPrecacheFlag << "\n" << kPrecacheContract << "\n"; }
    if (!engineSupportsPrecache(fixtureExe)) return 93;
    const PrecacheRun liveRun = runEngineHeadless(fixtureExe, widen(kPrecacheFlag), pdir, buildChildEnv(), 10000);
    if (!liveRun.spawned || liveRun.timedOut) return 94;
    std::filesystem::remove_all(pdir, precacheEc);

    std::wstring idir = std::wstring(tmp) + L"mcla_st_install";
    std::error_code ec;
    std::filesystem::remove_all(idir, ec);
    std::wstring sg = idir + L"\\game", ss = idir + L"\\src", sui = sg + L"\\launcher\\ui";
    std::filesystem::create_directories(ss + L"\\launcher\\ui", ec);
    CreateDirectoryW((ss + L"\\cache").c_str(), nullptr);
    CreateDirectoryW((ss + L"\\content").c_str(), nullptr);
    CreateDirectoryW((ss + L"\\game_data").c_str(), nullptr);
    writeFileAtomic(ss + L"\\mcla.exe", "mock-exe");
    writeFileAtomic(ss + L"\\SDL3.dll", "mock-sdl3");
    writeFileAtomic(ss + L"\\dxcompiler.dll", "mock-dxcompiler");
    writeFileAtomic(ss + L"\\dxil.dll", "mock-dxil");
    writeFileAtomic(ss + L"\\mcla.toml", "mcla_fps = 60\r\n");
    writeFileAtomic(ss + L"\\cache\\mcla.toml", "resolution_scale = 1\r\n");
    writeFileAtomic(ss + L"\\launcher\\ui\\index.html", "<html>mock</html>");
    writeFileAtomic(ss + L"\\content\\a.bin", "content");
    writeFileAtomic(ss + L"\\game_data\\b.bin", "data");
    std::string exeHash, sdlHash, dxcHash, dxilHash;
    if (!sha256OfFile(ss + L"\\mcla.exe", exeHash) ||
        !sha256OfFile(ss + L"\\SDL3.dll", sdlHash) ||
        !sha256OfFile(ss + L"\\dxcompiler.dll", dxcHash) ||
        !sha256OfFile(ss + L"\\dxil.dll", dxilHash)) return 53;
    EngineFile fixtureFiles[] = {
        { L"mcla.exe", L"", exeHash.c_str() },
        { L"SDL3.dll", L"", sdlHash.c_str() },
        { L"dxcompiler.dll", L"", dxcHash.c_str() },
        { L"dxil.dll", L"", dxilHash.c_str() },
    };
    const size_t fixtureCount = _countof(fixtureFiles);
    const auto fixtureCheck = [&](bool force = true) {
        return checkInstallImpl(sg, sui, fixtureFiles, fixtureCount, force);
    };
    if (fixtureCheck().markerValid) return 31;
    std::string ierr;
    if (!runInstall(ss, sg, sui, ierr, fixtureFiles, fixtureCount)) return 32;
    if (!fixtureCheck().markerValid) return 33;
    if (slurp(sg + kReadyRel).find(std::string("\"version\":\"") + kInstallVersion + "\"") == std::string::npos) return 34;
    if (slurp(sui + L"\\index.html") != "<html>mock</html>") return 36;
    if (!writeFileAtomic(sg + L"\\cache\\mcla.toml", "resolution_scale = 2\r\n") ||
        !fixtureCheck().markerValid) return 37;
    if (!CreateDirectoryW((sg + L"\\game_data\\mods").c_str(), nullptr) ||
        !writeFileAtomic(sg + L"\\game_data\\mods\\modlist.txt", "example\r\n") ||
        !fixtureCheck().markerValid) return 38;

    // A corrupt candidate must be rejected before any destination mutation.
    const std::wstring cand = idir + L"\\candidate";
    std::filesystem::create_directories(cand + L"\\cache", ec);
    std::filesystem::create_directories(cand + L"\\game_data", ec);
    std::filesystem::create_directories(cand + L"\\launcher\\ui", ec);
    writeFileAtomic(cand + L"\\mcla.exe", "candidate-exe");
    writeFileAtomic(cand + L"\\mcla.toml", "mcla_fps = 30\r\n");
    writeFileAtomic(cand + L"\\cache\\mcla.toml", "resolution_scale = 9\r\n");
    writeFileAtomic(cand + L"\\launcher\\ui\\index.html", "<html>candidate</html>");
    writeFileAtomic(cand + L"\\game_data\\b.bin", "candidate");
    writeFileAtomic(cand + L"\\SDL3.dll", "corrupt-sdl3");
    writeFileAtomic(cand + L"\\dxcompiler.dll", "mock-dxcompiler");
    writeFileAtomic(cand + L"\\dxil.dll", "mock-dxil");
    const std::string markerBefore = slurp(sg + kReadyRel);
    const std::string configBefore = slurp(sg + L"\\cache\\mcla.toml");
    std::string candidateError;
    if (runInstall(cand, sg, sui, candidateError, fixtureFiles, fixtureCount)) return 72;
    if (candidateError.find("SDL3.dll") == std::string::npos) return 73;
    if (slurp(sg + L"\\mcla.exe") != "mock-exe") return 74;
    if (slurp(sg + L"\\SDL3.dll") != "mock-sdl3") return 75;
    if (slurp(sg + kReadyRel) != markerBefore || !fixtureCheck().markerValid) return 76;
    if (slurp(sg + L"\\cache\\mcla.toml") != configBefore) return 77;

    // Missing, changed and restored runtime DLLs. The ready marker still
    // contains the original hash, so only an actual re-hash can detect these.
    const auto hasMissing = [](const InstallCheck& c, const char* needle) {
        return std::find(c.missing.begin(), c.missing.end(), needle) != c.missing.end();
    };
    const std::wstring sdlPath = sg + L"\\SDL3.dll", sdlStash = idir + L"\\SDL3.dll.stash";
    if (!CopyFileW(sdlPath.c_str(), sdlStash.c_str(), FALSE)) return 54;
    if (!DeleteFileW(sdlPath.c_str())) return 55;
    InstallCheck missingSdl = fixtureCheck(false);
    if (missingSdl.markerValid || !hasMissing(missingSdl, "SDL3.dll (missing)")) return 56;
    if (!CopyFileW(sdlStash.c_str(), sdlPath.c_str(), FALSE) || !fixtureCheck().markerValid) return 57;

    const std::wstring dxcPath = sg + L"\\dxcompiler.dll", dxcStash = idir + L"\\dxcompiler.dll.stash";
    if (!CopyFileW(dxcPath.c_str(), dxcStash.c_str(), FALSE)) return 58;
    if (!writeFileAtomic(dxcPath, "corrupt-dxcompiler")) return 59;
    InstallCheck badDxc = fixtureCheck(false);
    if (badDxc.markerValid || !hasMissing(badDxc, "hash mismatch: dxcompiler.dll")) return 60;
    if (!CopyFileW(dxcStash.c_str(), dxcPath.c_str(), FALSE) || !fixtureCheck().markerValid) return 61;

    const std::wstring dxilPath = sg + L"\\dxil.dll", dxilStash = idir + L"\\dxil.dll.stash";
    if (!CopyFileW(dxilPath.c_str(), dxilStash.c_str(), FALSE)) return 62;
    if (!DeleteFileW(dxilPath.c_str())) return 63;
    InstallCheck missingDxil = fixtureCheck(false);
    if (missingDxil.markerValid || !hasMissing(missingDxil, "dxil.dll (missing)")) return 64;
    if (!CopyFileW(dxilStash.c_str(), dxilPath.c_str(), FALSE) || !fixtureCheck().markerValid) return 65;

    // A forged marker with a wrong DLL hash is repairable only because the
    // actual file still matches the contract. A forged claim over a corrupt
    // or missing file stays invalid (covered above).
    std::string marker = slurp(sg + kReadyRel);
    const size_t dxilAt = marker.find(dxilHash);
    if (dxilAt == std::string::npos) return 66;
    marker.replace(dxilAt, dxilHash.size(), "deadbeef");
    if (!writeFileAtomic(sg + kReadyRel, marker)) return 67;
    InstallCheck forged = fixtureCheck();
    if (!forged.markerValid || !forged.markerNeedsRefresh) return 68;
    if (!writeReadyMarkerImpl(sg, sui, fixtureFiles, fixtureCount)) return 69;
    marker = slurp(sg + kReadyRel);
    if (marker.find(dxilHash) == std::string::npos || marker.find("deadbeef") != std::string::npos) return 70;
    if (!fixtureCheck(false).markerValid) return 71;

    writeFileAtomic(sg + L"\\mcla.exe", "tampered");
    if (fixtureCheck(false).markerValid) return 35;
    std::filesystem::remove_all(idir, ec);
    return 0;
}

static std::string g_cvarJson;
static void dumpCVars() {
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp);
    const std::wstring out = std::wstring(tmp) + L"mcla_cvars_" + std::to_wstring(GetCurrentProcessId()) + L".json";
    DeleteFileW(out.c_str());
    SetEnvironmentVariableW(L"MCLA_DUMP_CVARS", out.c_str());
    STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi = {};
    std::wstring cmd = L"\"" + g_mclaExe + L"\"";
    const BOOL started = CreateProcessW(g_mclaExe.c_str(), &cmd[0], nullptr, nullptr, FALSE,
                                        CREATE_NO_WINDOW, nullptr, g_gameDir.c_str(), &si, &pi);
    SetEnvironmentVariableW(L"MCLA_DUMP_CVARS", nullptr);
    if (!started) return;
    const bool exited = WaitForSingleObject(pi.hProcess, 10000) == WAIT_OBJECT_0;
    if (!exited) TerminateProcess(pi.hProcess, 1);
    DWORD code = 1; GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    std::string js = exited && code == 0 ? slurp(out) : std::string();
    DeleteFileW(out.c_str());
    const size_t a = js.find_first_not_of(" \t\r\n"), b = js.find_last_not_of(" \t\r\n");
    if (a != std::string::npos && js[a] == '[' && js[b] == ']') g_cvarJson = js.substr(a, b - a + 1);
}

static void eval(const std::string& js) {
    if (g_web) g_web->ExecuteScript(widen(js).c_str(), nullptr);
}

static const wchar_t kLarecompDisabledPrefix[] = L".disabled_";

static bool larecompReservedMod(const std::wstring& n) {
    return n.empty() || n[0] == L'.' || _wcsicmp(n.c_str(), L"textures_dump") == 0 ||
           _wcsicmp(n.c_str(), L"textures_replace") == 0 || _wcsicmp(n.c_str(), L"music") == 0;
}

static std::wstring larecompModsDir() {
    const std::wstring exeDir = dirOf(g_larecompExe);
    for (const wchar_t* n : { L"modloader", L"mods", L"models" }) {
        const DWORD a = GetFileAttributesW((exeDir + L"\\" + n).c_str());
        if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY)) return exeDir + L"\\" + n;
    }
    return exeDir + L"\\modloader";
}

static std::string larecompModsJson() {
    const std::wstring dir = larecompModsDir();
    std::vector<std::pair<std::string, bool>> mods;
    WIN32_FIND_DATAW fd = {};
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            const std::wstring n = fd.cFileName;
            const size_t pl = wcslen(kLarecompDisabledPrefix);
            if (n.size() > pl && n.compare(0, pl, kLarecompDisabledPrefix) == 0) mods.push_back({ narrow(n.substr(pl)), false });
            else if (!larecompReservedMod(n)) mods.push_back({ narrow(n), true });
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::sort(mods.begin(), mods.end());
    std::string out = "{\"modsDir\":\"" + jesc(narrow(dir)) + "\",\"mods\":[";
    for (size_t i = 0; i < mods.size(); ++i) {
        if (i) out += ",";
        out += "{\"name\":\"" + jesc(mods[i].first) + "\",\"enabled\":" + (mods[i].second ? "true" : "false") + "}";
    }
    return out + "]}";
}

static int larecompApplyModStates(const JVal& modsArr) {
    if (modsArr.type != JVal::ARR) return 0;
    const std::wstring dir = larecompModsDir();
    int failed = 0;
    for (const auto& item : modsArr.obj) {
        const JVal* n = jget(item.second, "name");
        const JVal* e = jget(item.second, "enabled");
        if (!n || n->type != JVal::STR || !e || e->type != JVal::BOOL) continue;
        const std::wstring name = widen(n->s);
        if (larecompReservedMod(name) || name.find_first_of(L"\\/:*?\"<>|") != std::wstring::npos || name == L"..") continue;
        const std::wstring on = dir + L"\\" + name, off = dir + L"\\" + kLarecompDisabledPrefix + name;
        const bool want = e->s == "true";
        const std::wstring& from = want ? off : on;
        const std::wstring& to = want ? on : off;
        if (!exists(from)) continue;
        if (exists(to) || !MoveFileW(from.c_str(), to.c_str())) ++failed;
    }
    return failed;
}

static std::wstring resolveModsDir(const std::wstring& gameDir = g_gameDir) {
    if (g_larecompMode) return larecompModsDir();
    const std::wstring gd = gameDir + L"\\game_data";
    const DWORD attr = GetFileAttributesW(gd.c_str());
    if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return gd + L"\\mods";
    }
    return gameDir + L"\\mods";
}

static std::string listModsJson(const std::wstring& gameDir = g_gameDir) {
    if (g_larecompMode) return larecompModsJson();
    const std::wstring modsDir = resolveModsDir(gameDir);
    std::vector<std::string> diskMods;
    WIN32_FIND_DATAW fd = {};
    HANDLE hFind = FindFirstFileW((modsDir + L"\\*").c_str(), &fd);
    if (hFind != INVALID_HANDLE_VALUE) {
        do {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) continue;
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            diskMods.push_back(narrow(fd.cFileName));
        } while (FindNextFileW(hFind, &fd));
        FindClose(hFind);
    }
    std::sort(diskMods.begin(), diskMods.end());

    struct ModEntry { std::string name; bool enabled; };
    std::vector<ModEntry> ordered;
    std::set<std::string> seen;
    std::set<std::string> diskSet(diskMods.begin(), diskMods.end());

    std::ifstream ml(modsDir + L"\\modlist.txt");
    if (ml.good()) {
        std::string line;
        while (std::getline(ml, line)) {
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
            size_t s = line.find_first_not_of(" \t");
            if (s == std::string::npos) continue;
            line = line.substr(s);
            bool enabled = true;
            if (line[0] == '#') {
                enabled = false;
                line.erase(0, 1);
                size_t s2 = line.find_first_not_of(" \t");
                if (s2 == std::string::npos) continue;
                line = line.substr(s2);
            }
            if (!diskSet.count(line) || seen.count(line)) continue;
            seen.insert(line);
            ordered.push_back({ line, enabled });
        }
    }
    for (const auto& m : diskMods) {
        if (!seen.count(m)) ordered.push_back({ m, true });
    }

    std::string out = "{\"modsDir\":\"" + jesc(narrow(modsDir)) + "\",\"mods\":[";
    for (size_t i = 0; i < ordered.size(); ++i) {
        if (i > 0) out += ",";
        out += "{\"name\":\"" + jesc(ordered[i].name) + "\",\"enabled\":" + (ordered[i].enabled ? "true" : "false") + "}";
    }
    out += "]}";
    return out;
}

static bool saveModlistFromJson(const JVal& modsArr, const std::wstring& gameDir = g_gameDir) {
    if (modsArr.type != JVal::ARR) return false;
    const std::wstring modsDir = resolveModsDir(gameDir);
    CreateDirectoryW(modsDir.c_str(), nullptr);
    std::string buf;
    for (const auto& item : modsArr.obj) {
        if (item.second.type != JVal::OBJ) continue;
        const JVal* n = jget(item.second, "name");
        const JVal* e = jget(item.second, "enabled");
        if (!n || n->type != JVal::STR || n->s.empty()) continue;
        if (n->s.find('/') != std::string::npos || n->s.find('\\') != std::string::npos || n->s == "..") continue;
        const bool enabled = !(e && (e->s == "false" || e->s == "0"));
        if (!enabled) buf += "#";
        buf += n->s + "\r\n";
    }
    return writeFileAtomic(modsDir + L"\\modlist.txt", buf);
}

static std::wstring buildChildEnv() {
    std::vector<std::wstring> kv;
    wchar_t* cur = GetEnvironmentStringsW();
    for (wchar_t* p = cur; *p; p += wcslen(p) + 1) if (*p != L'=') kv.push_back(p);
    FreeEnvironmentStringsW(cur);
    auto setEnv = [&](const std::wstring& e) {
        size_t eq = e.find(L'='); if (eq == std::wstring::npos || eq == 0) return;
        for (auto& o : kv)
            if (o.size() > eq && o[eq] == L'=' && _wcsnicmp(o.c_str(), e.c_str(), eq) == 0) { o = e; return; }
        kv.push_back(e);
    };

    wchar_t buf[256];
    GetPrivateProfileStringW(L"launcher", L"res", L"", buf, 256, g_ini.c_str());
    std::wstring res = buf;
    size_t x = res.find(L'x');
    if (x != std::wstring::npos) {
        int w = _wtoi(res.substr(0, x).c_str()), h = _wtoi(res.substr(x + 1).c_str());
        if (w >= 640 && w <= 7680 && h >= 480 && h <= 4320) {
            setEnv(L"MCLA_WINDOW_W=" + std::to_wstring(w));
            setEnv(L"MCLA_WINDOW_H=" + std::to_wstring(h));
        }
    }

    if (exists(g_ini)) {
        std::vector<wchar_t> sec(32768);
        GetPrivateProfileSectionW(L"env", sec.data(), (DWORD)sec.size(), g_ini.c_str());
        for (wchar_t* p = sec.data(); *p; p += wcslen(p) + 1) {
            std::wstring e = p;
            size_t c = e.find(L" ;"); if (c != std::wstring::npos) e.resize(c);
            while (!e.empty() && (e.back() == L' ' || e.back() == L'\r')) e.pop_back();
            if (e.empty() || e[0] == L';') continue;
            if (e.find(L'\n') != std::wstring::npos || e.find(L'\r') != std::wstring::npos) continue;
            size_t eq = e.find(L'='); if (eq == std::wstring::npos || eq == 0) continue;
            std::string k = narrow(e.substr(0, eq));
            std::string v = narrow(e.substr(eq + 1));
            if (!kGeneratedChildEnvAllowlist.count(k) && k != "MCLA_NO_GAMMA_LUT") continue;
            if (v.find('\0') != std::string::npos || v.find('\r') != std::string::npos || v.find('\n') != std::string::npos) continue;
            setEnv(e);
        }
    }

    std::wstring block;
    for (auto& e : kv) { block += e; block += L'\0'; }
    block += L'\0';
    return block;
}

static bool hasGame(const std::wstring& d) { return !d.empty() && exists(d + L"\\mcla.exe"); }
static bool hasLarecomp(const std::wstring& d) { return !d.empty() && exists(d + L"\\larecomp.exe"); }

static bool gameRunning() {
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0); if (s == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe = { sizeof(pe) }; bool r = false;
    for (BOOL ok = Process32FirstW(s, &pe); ok; ok = Process32NextW(s, &pe))
        if (_wcsicmp(pe.szExeFile, L"mcla.exe") == 0) { r = true; break; }
    CloseHandle(s); return r;
}

static std::filesystem::path careerSaveRoot() {
    PWSTR documents = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &documents)) && documents) {
        const auto root = std::filesystem::path(documents) / L"MCLA Saves";
        CoTaskMemFree(documents);
        std::error_code ec;
        std::filesystem::create_directories(root, ec);
        if (!ec && std::filesystem::is_directory(root, ec)) return root;
    }
    return std::filesystem::path(g_gameDir) / L"content" / L"saves";
}

static bool readCareerFile(const std::filesystem::path& file, std::string& bytes, bool& found) {
    found = false;
    const DWORD attributes = GetFileAttributesW(file.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        const DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
    if (attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) return false;
    std::ifstream stream(file, std::ios::binary | std::ios::ate);
    if (!stream) return false;
    const auto size = stream.tellg();
    if (size < 0 || size > static_cast<std::streamoff>(career_save::kMaxBytes)) return false;
    bytes.resize(static_cast<size_t>(size));
    stream.seekg(0);
    if (!stream.read(bytes.data(), static_cast<std::streamsize>(bytes.size()))) return false;
    found = true;
    return true;
}

struct CareerImport {
    std::filesystem::path root;
    std::filesystem::path destination;
    std::string incoming;
    std::string previous;
    bool hadSave = false;
};

static bool isDirectSaveDirectory(const std::filesystem::path& path) {
    const DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES)
        return (attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) == FILE_ATTRIBUTE_DIRECTORY;
    const DWORD error = GetLastError();
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
}

static bool careerDestinationSafe(const CareerImport& plan) {
    return isDirectSaveDirectory(plan.root / L"00000001") &&
        isDirectSaveDirectory(plan.destination.parent_path()) &&
        isDirectSaveDirectory(plan.root / L"Launcher Backups");
}

static bool planCareerImport(const std::filesystem::path& source, const std::filesystem::path& root,
                             CareerImport& plan, std::wstring& error) {
    plan = {};
    bool found = false;
    if (!readCareerFile(source, plan.incoming, found) || !found) {
        error = L"The selected file could not be read or exceeds the save size limit.";
        return false;
    }
    const std::string_view header = plan.incoming;
    if (!career_save::isXboxSave(header)) {
        const bool ps3 = _wcsicmp(source.filename().c_str(), L"RAGE.SAV") == 0 ||
            (header.size() >= 4 && career_save::readBe32(header, 0) == career_save::kPlayStationVersion);
        if (ps3) error = L"PlayStation 3 and RPCS3 saves need conversion before import.";
        else if (header.substr(0, 4) == "CON " || header.substr(0, 4) == "LIVE" ||
                 header.substr(0, 4) == "PIRS" || header.substr(0, 2) == "PK")
            error = L"Extract mc4.sav from the package first, then choose the loose file.";
        else error = L"The file is not a valid Midnight Club: Los Angeles Xbox 360 career save.";
        return false;
    }
    plan.root = root;
    plan.destination = root / L"00000001" / L"mc4.sav" / L"mc4.sav";
    if (!careerDestinationSafe(plan)) {
        error = L"The save destination or backup folder is not a regular directory.";
        return false;
    }
    if (exists((root / L"Backups" / L"00000001" / L"mc4.sav.inprogress").wstring())) {
        error = L"The game has a pending save recovery. Start and close the game before importing.";
        return false;
    }
    if (!readCareerFile(plan.destination, plan.previous, plan.hadSave)) {
        error = L"The current save could not be read safely for backup.";
        return false;
    }
    return true;
}

static bool applyCareerImport(const CareerImport& plan, std::filesystem::path& backup, std::wstring& error) {
    backup.clear();
    if (!careerDestinationSafe(plan) || !career_save::isXboxSave(plan.incoming) ||
        exists((plan.root / L"Backups" / L"00000001" / L"mc4.sav.inprogress").wstring())) {
        error = L"The save or recovery status changed. Check the game and try again.";
        return false;
    }
    std::string current;
    bool found = false;
    if (!readCareerFile(plan.destination, current, found) || found != plan.hadSave || current != plan.previous) {
        error = L"The current save changed after preview. Select the source again.";
        return false;
    }
    std::error_code ec;
    if (found) {
        GUID id{};
        wchar_t name[40] = {};
        if (FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id, name, _countof(name))) {
            error = L"Could not allocate a backup name.";
            return false;
        }
        const auto folder = plan.root / L"Launcher Backups" / name;
        std::filesystem::create_directories(folder, ec);
        backup = folder / L"mc4.sav";
        if (ec || !writeFileAtomic(backup.wstring(), current)) {
            error = L"Could not back up the current save. Import was cancelled.";
            return false;
        }
    }
    const auto package = plan.destination.parent_path();
    std::filesystem::create_directories(package, ec);
    if (ec || !writeFileAtomic(plan.destination.wstring(), plan.incoming)) {
        error = L"Could not write the imported save.";
        return false;
    }
    return true;
}

static void importCareerSave() {
    const auto report = [](const std::wstring& message) {
        MessageBoxW(g_hwnd, message.c_str(), L"Import career save", MB_OK | MB_ICONWARNING);
    };
    if (gameRunning()) { report(L"Close Midnight Club: Los Angeles before importing."); return; }
    wchar_t selected[32768] = {};
    OPENFILENAMEW choose{sizeof(choose)};
    choose.hwndOwner = g_hwnd;
    choose.lpstrFile = selected;
    choose.nMaxFile = _countof(selected);
    choose.lpstrFilter = L"Career save (mc4.sav)\0mc4.sav\0Save files (*.sav)\0*.sav\0All files\0*.*\0\0";
    choose.lpstrTitle = L"Select the loose mc4.sav from Xenia";
    choose.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&choose)) return;

    CareerImport plan;
    std::wstring error;
    if (!planCareerImport(selected, careerSaveRoot(), plan, error)) { report(error); return; }
    const std::wstring prompt = L"Xbox 360 career save, version 14\n\nSource\n" + std::wstring(selected) +
        L"\n\nSize\n" + std::to_wstring(plan.incoming.size()) + L" bytes\n\nDestination\n" +
        plan.destination.wstring() + (plan.hadSave ?
        L"\n\nThe current career will be backed up in Launcher Backups before replacement." :
        L"\n\nA new career will be installed.");
    if (MessageBoxW(g_hwnd, prompt.c_str(), L"Preview career import",
        MB_OKCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2) != IDOK) return;
    HANDLE mutex = CreateMutexW(nullptr, FALSE, L"Local\\MCLA_Launcher_Career_Import");
    if (!mutex) { report(L"Could not lock the save importer."); return; }
    const DWORD wait = WaitForSingleObject(mutex, 0);
    if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED) {
        CloseHandle(mutex);
        report(L"Another launcher is importing a save.");
        return;
    }
    std::filesystem::path backup;
    const bool running = gameRunning();
    const bool installed = !running && applyCareerImport(plan, backup, error);
    ReleaseMutex(mutex);
    CloseHandle(mutex);
    if (running) { report(L"Close Midnight Club: Los Angeles before importing."); return; }
    if (!installed) { report(error); return; }
    eval("showToast('CAREER SAVE IMPORTED');");
}

static bool saveImportSelfTest(const std::wstring& scratch) {
    const std::filesystem::path root(scratch);
    const auto source = root / L"xenia.sav";
    const auto append32 = [](std::string& bytes, uint32_t n) {
        for (int shift = 24; shift >= 0; shift -= 8) bytes += static_cast<char>(n >> shift);
    };
    std::string payload;
    append32(payload, career_save::kXboxVersion);
    append32(payload, static_cast<uint32_t>(career_save::kSections.size()));
    for (const auto& [name, size] : career_save::kSections) {
        append32(payload, static_cast<uint32_t>(name.size()));
        payload += name;
        payload += '\x01';
        append32(payload, static_cast<uint32_t>(size));
        payload.append(size, '\0');
    }
    std::error_code ec;
    std::filesystem::create_directories(root, ec);
    CareerImport plan;
    std::wstring error;
    std::filesystem::path backup;
    bool ok = !ec && writeFileAtomic(source.wstring(), payload) && planCareerImport(source, root, plan, error) &&
        !plan.hadSave && !exists(plan.destination.wstring()) && applyCareerImport(plan, backup, error) &&
        backup.empty() && slurp(plan.destination.wstring()) == payload;
    std::string changed = payload;
    changed.back() = '\x01';
    ok = ok && writeFileAtomic(source.wstring(), changed) && planCareerImport(source, root, plan, error) &&
        plan.hadSave && applyCareerImport(plan, backup, error) && slurp(backup.wstring()) == payload &&
        slurp(plan.destination.wstring()) == changed;
    ok = ok && !applyCareerImport(plan, backup, error) && slurp(plan.destination.wstring()) == changed &&
        !career_save::isXboxSave(std::string_view(payload).substr(0, payload.size() - 1)) &&
        !career_save::isXboxSave(payload + "extra");
    payload[3] = static_cast<char>(career_save::kPlayStationVersion);
    ok = ok && writeFileAtomic(source.wstring(), payload) && !planCareerImport(source, root, plan, error) &&
        error.find(L"RPCS3") != std::wstring::npos;
    std::filesystem::remove_all(root, ec);
    return ok && !ec;
}

static void launchGame() {
    InstallCheck c = checkInstall(g_gameDir, g_uiDir, true);
    if (!c.markerValid) {
        eval("if(window.MCLALauncherAPI&&window.MCLALauncherAPI.loadInstallStatus){window.MCLALauncherAPI.loadInstallStatus(" + installStatusJson(g_gameDir, g_uiDir, false) + ")}");
        eval("if(typeof switchTab==='function'){switchTab('main','next')}");
        return;
    }
    if (!exists(g_mclaExe)) { MessageBoxW(g_hwnd, (L"mcla.exe not found:\n"+g_mclaExe).c_str(), L"MCLA Launcher", MB_ICONERROR); return; }
    if (gameRunning()) { MessageBoxW(g_hwnd, L"mcla.exe is already running.", L"MCLA Launcher", MB_ICONINFORMATION); return; }
    STARTUPINFOW si = { sizeof(si) }; PROCESS_INFORMATION pi = {};
    std::wstring cmd = L"\"" + g_mclaExe + L"\"";
    std::wstring env = buildChildEnv();
    wchar_t dbg[8] = {};
    const bool debugConsole = GetEnvironmentVariableW(L"MCLA_DEBUG_CONSOLE", dbg, 8) > 0 && dbg[0] == L'1';
    const DWORD flags = CREATE_UNICODE_ENVIRONMENT | (debugConsole ? 0 : CREATE_NO_WINDOW);
    if (CreateProcessW(g_mclaExe.c_str(), &cmd[0], nullptr, nullptr, FALSE, flags, (void*)env.c_str(), g_gameDir.c_str(), &si, &pi)) {
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    } else MessageBoxW(g_hwnd, L"Cannot start mcla.exe", L"MCLA Launcher", MB_ICONERROR);
}
static void openFolder(const std::wstring& p) {
    ShellExecuteW(nullptr, L"open", p.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// Headless pipeline precache: mcla.exe --precache-pipelines.
// The engine flag is an explicit capability contract. A legacy engine that
// lacks the literal flag is never launched, so clicking this action can never
// fall through into a normal gameplay probe. The guard is a read-only scan of
// the installed, marker-validated engine binary.
static const DWORD kPrecacheTimeoutMs = 10u * 60u * 1000u;
static const UINT WM_APP_PRECACHE_DONE = WM_APP + 0x51;

static bool streamContainsTokens(const std::wstring& path, const std::vector<std::string>& tokens) {
    if (tokens.empty()) return false;
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::vector<std::string> wide(tokens.size());
    size_t keep = 0;
    for (size_t i = 0; i < tokens.size(); ++i) {
        if (tokens[i].empty()) return false;
        wide[i].reserve(tokens[i].size() * 2);
        for (char c : tokens[i]) { wide[i] += c; wide[i] += '\0'; }  // UTF-16LE ASCII literal
        keep = (std::max)(keep, (std::max)(tokens[i].size(), wide[i].size()) - 1);
    }
    std::vector<bool> found(tokens.size(), false);
    std::string carry;
    std::vector<char> buf(1u << 20);
    unsigned long long total = 0;
    const unsigned long long limit = 512ull * 1024ull * 1024ull;
    while (f && total < limit) {
        f.read(buf.data(), (std::streamsize)buf.size());
        const std::streamsize n = f.gcount();
        if (n <= 0) break;
        total += (unsigned long long)n;
        std::string chunk = carry + std::string(buf.data(), (size_t)n);
        bool all = true;
        for (size_t i = 0; i < tokens.size(); ++i) {
            if (!found[i] && (chunk.find(tokens[i]) != std::string::npos ||
                              chunk.find(wide[i]) != std::string::npos)) found[i] = true;
            if (!found[i]) all = false;
        }
        if (all) return true;
        carry = chunk.size() > keep ? chunk.substr(chunk.size() - keep) : chunk;
    }
    return false;
}

static bool engineSupportsPrecache(const std::wstring& exe) {
    return exists(exe) && streamContainsTokens(exe, { kPrecacheFlag, kPrecacheContract });
}

static PrecacheRun runEngineHeadless(const std::wstring& exe, const std::wstring& args,
                                     const std::wstring& cwd, const std::wstring& env, DWORD timeoutMs) {
    PrecacheRun run;
    STARTUPINFOW si = { sizeof(si) };
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi = {};
    std::wstring cmd = L"\"" + exe + L"\" " + args;
    const DWORD flags = CREATE_UNICODE_ENVIRONMENT | CREATE_NO_WINDOW;
    if (!CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, FALSE, flags,
                        (void*)env.c_str(), cwd.c_str(), &si, &pi)) return run;
    run.spawned = true;
    const DWORD wait = WaitForSingleObject(pi.hProcess, timeoutMs);
    if (wait == WAIT_TIMEOUT) {
        run.timedOut = true;
        TerminateProcess(pi.hProcess, 4);
        WaitForSingleObject(pi.hProcess, 5000);
    }
    DWORD code = 1;
    if (!GetExitCodeProcess(pi.hProcess, &code)) code = 1;
    run.exitCode = code;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return run;
}

static const char* precacheStateName(PrecacheState s) {
    switch (s) {
    case PrecacheState::Checking: return "checking";
    case PrecacheState::Running: return "running";
    case PrecacheState::Done: return "done";
    case PrecacheState::Incomplete: return "incomplete";
    case PrecacheState::Timeout: return "timeout";
    case PrecacheState::Unsupported: return "unsupported";
    case PrecacheState::Missing: return "missing";
    case PrecacheState::Busy: return "busy";
    default: return "failed";
    }
}

static PrecacheReport precachePipelinesBlocking(const std::wstring& exe, const std::wstring& cwd,
                                                const std::wstring& env, DWORD timeoutMs,
                                                const PrecacheRunner& runner) {
    PrecacheReport r;
    if (!exists(exe)) {
        r.state = PrecacheState::Missing;
        r.detail = "mcla.exe not found";
        return r;
    }
    if (!engineSupportsPrecache(exe)) {
        r.state = PrecacheState::Unsupported;
        r.detail = "installed engine does not advertise --precache-pipelines";
        return r;
    }
    const PrecacheRun run = runner(exe, widen(kPrecacheFlag), cwd, env, timeoutMs);
    r.launched = run.spawned;
    r.exitCode = run.exitCode;
    if (!run.spawned) {
        r.state = PrecacheState::Failed;
        r.detail = "cannot start mcla.exe";
    } else if (run.timedOut) {
        r.state = PrecacheState::Timeout;
        r.detail = "headless run exceeded the bounded wait";
    } else if (run.exitCode == 0) {
        r.state = PrecacheState::Done;
        r.detail = "driver replay completed";
    } else if (run.exitCode == 4) {
        r.state = PrecacheState::Incomplete;
        r.detail = "incomplete or no verified records";
    } else {
        r.state = PrecacheState::Failed;
        r.detail = "engine exited with status " + std::to_string(run.exitCode);
    }
    return r;
}

static std::string precacheStatusJs(const PrecacheReport& r) {
    return "if(window.MCLALauncherAPI&&window.MCLALauncherAPI.setPrecacheStatus){"
           "window.MCLALauncherAPI.setPrecacheStatus({state:'" + std::string(precacheStateName(r.state)) +
           "',launched:" + (r.launched ? "true" : "false") +
           ",exitCode:" + std::to_string(r.exitCode) +
           ",detail:\"" + jesc(r.detail) + "\"})}";
}

static std::atomic<bool> g_precacheRunning(false);
static std::mutex g_precacheMutex;
static std::unique_ptr<PrecacheReport> g_precachePending;

// LARecomp mode: larecomp.exe --dump_settings_ui / --probe_machine are read-only
// probes that write settings-ui.json, machine.json and read larecomp.toml next to
// the exe. They run hidden and never share the MCLA install contract.
static const UINT WM_APP_LARECOMP_DONE = WM_APP + 0x52;
static const DWORD kLarecompTimeoutMs = 60u * 1000u;
struct LarecompPayload {
    std::string ui = "{}";
    std::string machine = "{}";
    std::string manifest = "null";
    std::string profiles = "{\"list\":[],\"marker\":\"\"}";
    std::string toml;
    std::string error;
    std::wstring userRoot;
};
static const UINT WM_APP_LARECOMP_JS = WM_APP + 0x53;
static std::mutex g_larecompJsMutex;
static std::vector<std::string> g_larecompJs;
static std::atomic<bool> g_larecompSetupRunning(false);
static std::wstring g_larecompUserRoot;
static std::atomic<bool> g_larecompRunning(false);
static std::mutex g_larecompMutex;
static std::unique_ptr<LarecompPayload> g_larecompPending;

static bool validJsonObject(const std::string& text) {
    size_t pos = 0;
    JVal v = jparse(text, pos);
    if (v.type != JVal::OBJ) return false;
    return text.find_first_not_of(" \t\r\n", pos) == std::string::npos;
}

static std::string readJsonObject(const std::wstring& path, const char* label,
                                  std::vector<std::string>& errors) {
    if (!exists(path)) {
        errors.push_back(std::string(label) + " missing");
        return "{}";
    }
    const std::string text = slurp(path);
    if (!validJsonObject(text)) {
        errors.push_back(std::string(label) + " is not a valid JSON object");
        return "{}";
    }
    return text;
}

static bool runLarecompTool(const std::wstring& exe, const std::wstring& args,
                            const std::wstring& cwd, DWORD timeoutMs, std::string& error) {
    STARTUPINFOW si = { sizeof(si) };
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi = {};
    std::wstring cmd = L"\"" + exe + L"\" " + args;
    if (!CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                        nullptr, cwd.c_str(), &si, &pi)) {
        error = narrow(args) + " could not start";
        return false;
    }
    const DWORD wait = WaitForSingleObject(pi.hProcess, timeoutMs);
    if (wait == WAIT_TIMEOUT) {
        TerminateProcess(pi.hProcess, 4);
        WaitForSingleObject(pi.hProcess, 5000);
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        error = narrow(args) + " timed out";
        return false;
    }
    DWORD code = 1;
    if (!GetExitCodeProcess(pi.hProcess, &code)) code = 1;
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    if (code != 0) {
        error = narrow(args) + " exited with code " + std::to_string(code);
        return false;
    }
    return true;
}

static std::string larecompLoadJs(const LarecompPayload& payload) {
    std::string js = "if(window.MCLALauncherAPI&&window.MCLALauncherAPI.loadLarecomp){"
                     "window.MCLALauncherAPI.loadLarecomp({ui:" + payload.ui +
                     ",machine:" + payload.machine + ",manifest:" + payload.manifest +
                     ",profiles:" + payload.profiles + ",toml:\"" + jesc(payload.toml) + "\"";
    if (!payload.error.empty()) js += ",error:\"" + jesc(payload.error) + "\"";
    return js + "});}";
}

static void postLarecompJs(std::string js) {
    {
        std::lock_guard<std::mutex> lock(g_larecompJsMutex);
        g_larecompJs.push_back(std::move(js));
    }
    PostMessageW(g_hwnd, WM_APP_LARECOMP_JS, 0, 0);
}

static bool larecompHexName(const std::wstring& n, size_t len) {
    if (n.size() != len) return false;
    for (wchar_t c : n) if (!iswxdigit(c)) return false;
    return true;
}

static std::string larecompProfilesJson(const std::wstring& root) {
    std::string marker;
    if (exists(root + L"\\.profile")) {
        marker = slurp(root + L"\\.profile").substr(0, 255);
        while (!marker.empty() && (marker.back() == '\n' || marker.back() == '\r')) marker.pop_back();
    }
    std::string list;
    WIN32_FIND_DATAW fd{};
    HANDLE h = root.empty() ? INVALID_HANDLE_VALUE : FindFirstFileW((root + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            std::wstring n = fd.cFileName, lower = n;
            for (auto& c : lower) c = towlower(c);
            if (n.empty() || n[0] == L'.' || lower == L"cache" || lower == L"achievements" ||
                lower == L"ratemyride" || lower == L"leaderboards" ||
                larecompHexName(n, 16) || larecompHexName(n, 8)) continue;
            if (!exists(root + L"\\" + n + L"\\545407F8")) continue;
            if (!list.empty()) list += ",";
            list += "\"" + jesc(narrow(n)) + "\"";
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    return "{\"list\":[" + list + "],\"marker\":\"" + jesc(marker) + "\"}";
}

static std::wstring larecompGameRoot(const std::wstring& exeDir) {
    const wchar_t* names[] = { L"MCLA_Game_Files", L"game", L"assets", L"" };
    std::wstring dir = exeDir;
    for (int up = 0; up < 8 && !dir.empty(); ++up) {
        for (const wchar_t* n : names) {
            const std::wstring cand = *n ? dir + L"\\" + n : dir;
            WIN32_FIND_DATAW fd{};
            HANDLE h = FindFirstFileW((cand + L"\\xarchive_*.rpf").c_str(), &fd);
            if (h != INVALID_HANDLE_VALUE) {
                FindClose(h);
                if (exists(cand + L"\\default.xex")) return cand;
            }
        }
        const std::wstring parent = dirOf(dir);
        if (parent == dir) break;
        dir = parent;
    }
    return {};
}

static bool larecompInstall(const std::wstring& folder, const std::wstring& iso, std::string& error,
                            const InstallProgress& progress = nullptr) {
    const std::wstring exeDir = dirOf(g_larecompExe);
    const std::wstring dest = exeDir + L"\\MCLA_Game_Files";
    if (!iso.empty()) {
        if (!extractIsoFiles(iso, dest, error, progress)) return false;
    } else {
        if (folder.empty() || !exists(folder + L"\\default.xex")) { error = "choose the game ISO or a folder with default.xex"; return false; }
        SHCreateDirectoryExW(nullptr, dest.c_str(), nullptr);
        for (int i = 0; i < kMclaIsoManifestCount; ++i) {
            const std::wstring name = widen(kMclaIsoManifest[i].name);
            const std::wstring from = folder + L"\\" + name, to = dest + L"\\" + name;
            if (!exists(from) || samePath(from, to)) continue;
            if (progress) progress(i, kMclaIsoManifestCount, kMclaIsoManifest[i].name);
            if (!CopyFileW(from.c_str(), to.c_str(), FALSE)) { error = "copy failed: " + narrow(name); return false; }
        }
    }
    std::vector<std::string> required = { "default.xex", "xarchive_cache.rpf" };
    std::vector<std::string> hashes;
    if (exists(exeDir + L"\\install-manifest.json")) {
        size_t at = 0;
        const JVal manifest = jparse(slurp(exeDir + L"\\install-manifest.json"), at);
        if (const JVal* game = jget(manifest, "game")) {
            if (const JVal* r = jget(*game, "required_files"); r && r->type == JVal::ARR) {
                required.clear();
                for (const auto& kv : r->obj) if (kv.second.type == JVal::STR) required.push_back(kv.second.s);
            }
            if (const JVal* x = jget(*game, "xex_sha256"); x && x->type == JVal::ARR)
                for (const auto& kv : x->obj) if (kv.second.type == JVal::STR) hashes.push_back(kv.second.s);
        }
    }
    for (const std::string& f : required) {
        if (f.find_first_of("\\/:") != std::string::npos) continue;
        if (!exists(dest + L"\\" + widen(f))) { error = "missing after install: " + f; return false; }
    }
    if (!hashes.empty()) {
        std::string hex;
        if (!sha256OfFileCached(dest + L"\\default.xex", hex, true)) { error = "cannot read default.xex"; return false; }
        for (auto& c : hex) c = (char)tolower((unsigned char)c);
        bool known = false;
        for (std::string h : hashes) {
            for (auto& c : h) c = (char)tolower((unsigned char)c);
            known = known || h == hex;
        }
        if (!known) {
            if (iso.empty() && samePath(folder, dest)) {
                error = "default.xex is not the version LARecomp supports (sha256 " + hex.substr(0, 12) + "...)";
                return false;
            }
            MoveFileExW((dest + L"\\default.xex").c_str(), (dest + L"\\default.xex.rejected").c_str(), MOVEFILE_REPLACE_EXISTING);
            error = "default.xex is not the version LARecomp supports (sha256 " + hex.substr(0, 12) + "...), kept as default.xex.rejected";
            return false;
        }
    }
    return true;
}

static void startLarecompDump();
static std::atomic<bool> g_larecompInstalling(false);

static void startLarecompInstall() {
    bool expected = false;
    if (!g_larecompInstalling.compare_exchange_strong(expected, true)) return;
    const std::wstring folder = g_installSource, iso = g_isoPath;
    std::thread([folder, iso]() {
        std::string err;
        const bool ok = larecompInstall(folder, iso, err, [](long long done, long long total, const char* name) {
            const int pct = total > 0 ? (int)(done * 100 / total) : 0;
            postLarecompJs("window.__mclaInstallFile=\"" + jesc(name) + "\";window.MCLALauncherAPI.setInstallProgress(" +
                           std::to_string(pct) + ",'copy')");
        });
        postLarecompJs("window.__mclaInstallFile='';window.MCLALauncherAPI.installFinished(" + std::string(ok ? "true" : "false") +
                       ",'" + jesc(err) + "');window.MCLALauncherAPI.loadInstallStatus(" +
                       installStatusJson(g_gameDir, g_uiDir) + ")");
        g_larecompInstalling.store(false);
        if (ok) startLarecompDump();
    }).detach();
}

static std::vector<std::string> splitBar(const std::string& s) {
    std::vector<std::string> out;
    size_t start = 0;
    for (size_t i = 0; i <= s.size(); ++i) {
        if (i == s.size() || s[i] == '|') { out.push_back(s.substr(start, i - start)); start = i + 1; }
    }
    return out;
}

static std::string runLarecompStep(const std::wstring& exe, const std::wstring& args, const std::wstring& cwd,
                                   const std::string& prefix, DWORD timeoutMs, const std::string& idJs) {
    SECURITY_ATTRIBUTES sa = { sizeof(sa), nullptr, TRUE };
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return "could not start";
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si = { sizeof(si) };
    si.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = wr; si.hStdError = wr; si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi = {};
    std::wstring cmd = L"\"" + exe + L"\" " + args;
    const BOOL started = CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                                        nullptr, cwd.c_str(), &si, &pi);
    CloseHandle(wr);
    if (!started) { CloseHandle(rd); return "could not start"; }
    std::string result, pending, phase;
    const ULONGLONG deadline = GetTickCount64() + timeoutMs;
    char buf[4096];
    for (;;) {
        DWORD avail = 0;
        if (!PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr)) break;
        if (avail == 0) {
            if (WaitForSingleObject(pi.hProcess, 50) == WAIT_OBJECT_0) {
                if (PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr) && avail) continue;
                break;
            }
            if (GetTickCount64() > deadline) { TerminateProcess(pi.hProcess, 4); result = "timed out"; break; }
            continue;
        }
        DWORD got = 0;
        if (!ReadFile(rd, buf, (std::min)(avail, (DWORD)sizeof(buf)), &got, nullptr) || !got) break;
        pending.append(buf, got);
        size_t nl;
        while ((nl = pending.find('\n')) != std::string::npos) {
            std::string line = pending.substr(0, nl);
            pending.erase(0, nl + 1);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.compare(0, prefix.size(), prefix) != 0) continue;
            const std::vector<std::string> f = splitBar(line.substr(prefix.size()));
            if (f.empty()) continue;
            if (f[0] == "phase" && f.size() >= 3) {
                phase = f[2];
                postLarecompJs("window.MCLALauncherAPI.larecompSetup({" + idJs + ",phase:\"" + jesc(phase) + "\",done:0,steps:" + std::to_string(atoi(f[1].c_str())) + "})");
            } else if (f[0] == "step" && f.size() >= 3) {
                postLarecompJs("window.MCLALauncherAPI.larecompSetup({" + idJs + ",phase:\"" + jesc(phase) + "\",done:" + std::to_string(atoi(f[1].c_str())) + ",steps:" + std::to_string(atoi(f[2].c_str())) + "})");
            } else if (f[0] == "result" && f.size() >= 2) {
                result = f[1];
            }
        }
    }
    WaitForSingleObject(pi.hProcess, 5000);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess); CloseHandle(rd);
    if (result.empty()) result = code == 0 ? "ok" : "exit code " + std::to_string(code);
    return result;
}

struct LarecompStep { std::string id, flag, prefix; std::vector<std::string> args; std::vector<std::string> ok; DWORD timeoutMs; };

static bool startLarecompProcess(const std::wstring& extraArgs) {
    const std::wstring cwd = dirOf(g_larecompExe);
    STARTUPINFOW si = { sizeof(si) }; PROCESS_INFORMATION pi = {};
    std::wstring cmd = L"\"" + g_larecompExe + L"\"" + extraArgs;
    if (!CreateProcessW(g_larecompExe.c_str(), &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, cwd.c_str(), &si, &pi)) return false;
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return true;
}

static bool larecompProfileNameOk(const std::string& n) {
    if (n.empty() || n.size() > 32 || n[0] == '.' || n.back() == '.' || n.back() == ' ') return false;
    for (unsigned char c : n) if (c < 0x20 || strchr("<>:\"/\\|?*", c)) return false;
    return true;
}

static void prepareAndLaunchLarecomp(std::vector<LarecompStep> steps, std::string profile) {
    if (!g_larecompMode || !exists(g_larecompExe)) {
        MessageBoxW(g_hwnd, L"larecomp.exe not found.", L"MCLA Launcher", MB_ICONERROR);
        return;
    }
    bool expected = false;
    if (!g_larecompSetupRunning.compare_exchange_strong(expected, true)) return;
    if (!profile.empty() && larecompProfileNameOk(profile) && !g_larecompUserRoot.empty()) {
        CreateDirectoryW(g_larecompUserRoot.c_str(), nullptr);
        writeFileAtomic(g_larecompUserRoot + L"\\.profile", profile);
    } else {
        profile.clear();
    }
    const std::wstring exe = g_larecompExe;
    const std::wstring gameRoot = larecompGameRoot(dirOf(exe));
    std::thread([exe, gameRoot, steps, profile]() {
        const int total = (int)steps.size();
        for (int i = 0; i < total; ++i) {
            const LarecompStep& s = steps[i];
            std::wstring args = widen(s.flag);
            for (const std::string& a : s.args) {
                if (a.find("{game_root}") != std::string::npos) {
                    if (gameRoot.empty()) continue;
                    std::string filled = a;
                    filled.replace(filled.find("{game_root}"), 11, narrow(gameRoot));
                    args += L" \"" + widen(filled) + L"\"";
                } else if (a.find('{') == std::string::npos) {
                    args += L" " + widen(a);
                }
            }
            const std::string idJs = "id:\"" + jesc(s.id) + "\",index:" + std::to_string(i) + ",total:" + std::to_string(total);
            postLarecompJs("window.MCLALauncherAPI.larecompSetup({" + idJs + ",phase:\"\",done:0,steps:0})");
            const std::string status = runLarecompStep(exe, args, dirOf(exe), s.prefix, s.timeoutMs, idJs);
            const bool ok = s.ok.empty() || std::find(s.ok.begin(), s.ok.end(), status) != s.ok.end();
            postLarecompJs("window.MCLALauncherAPI.larecompSetup({" + idJs + ",status:\"" + jesc(status) + "\",ok:" + (ok ? "true" : "false") + "})");
        }
        const std::wstring extra = profile.empty() ? std::wstring() : L" \"--user_name=" + widen(profile) + L"\"";
        const bool started = startLarecompProcess(extra);
        postLarecompJs(std::string("window.MCLALauncherAPI.larecompSetup({finished:true,started:") + (started ? "true" : "false") + "})");
        g_larecompSetupRunning.store(false);
    }).detach();
}

static std::vector<LarecompStep> larecompStepsFrom(const JVal* arr) {
    std::vector<LarecompStep> out;
    if (!arr || arr->type != JVal::ARR) return out;
    for (const auto& kv : arr->obj) {
        const JVal& o = kv.second;
        const JVal* id = jget(o, "id"); const JVal* flag = jget(o, "flag"); const JVal* prefix = jget(o, "prefix");
        if (!id || !flag || id->type != JVal::STR || flag->type != JVal::STR || flag->s.compare(0, 2, "--") != 0) continue;
        if (flag->s.find_first_of(" \"&|<>^") != std::string::npos) continue;
        LarecompStep s{ id->s, flag->s, prefix && prefix->type == JVal::STR ? prefix->s : std::string(), {}, {}, 25u * 60u * 1000u };
        if (const JVal* a = jget(o, "args"); a && a->type == JVal::ARR)
            for (const auto& x : a->obj) if (x.second.type == JVal::STR && x.second.s.compare(0, 2, "--") == 0 && x.second.s.find('"') == std::string::npos) s.args.push_back(x.second.s);
        if (const JVal* k = jget(o, "ok"); k && k->type == JVal::ARR)
            for (const auto& x : k->obj) if (x.second.type == JVal::STR) s.ok.push_back(x.second.s);
        if (const JVal* t = jget(o, "timeout_min"); t && t->type == JVal::NUM) {
            const int m = atoi(t->s.c_str());
            if (m > 0 && m <= 120) s.timeoutMs = (DWORD)m * 60u * 1000u;
        }
        out.push_back(std::move(s));
    }
    return out;
}

static void startLarecompDump() {
    if (!g_larecompMode || g_larecompExe.empty()) return;
    bool expected = false;
    if (!g_larecompRunning.compare_exchange_strong(expected, true)) return;
    const std::wstring exe = g_larecompExe;
    std::thread([exe]() {
        LarecompPayload payload;
        const std::wstring cwd = dirOf(exe);
        std::vector<std::string> errors;
        std::string error;
        if (!runLarecompTool(exe, L"--dump_settings_ui", cwd, kLarecompTimeoutMs, error))
            errors.push_back("dump_settings_ui: " + error);
        error.clear();
        if (!runLarecompTool(exe, L"--probe_machine", cwd, kLarecompTimeoutMs, error))
            errors.push_back("probe_machine: " + error);
        payload.ui = readJsonObject(cwd + L"\\settings-ui.json", "settings-ui.json", errors);
        payload.machine = readJsonObject(cwd + L"\\machine.json", "machine.json", errors);
        payload.toml = exists(cwd + L"\\larecomp.toml") ? slurp(cwd + L"\\larecomp.toml") : std::string();
        if (exists(cwd + L"\\install-manifest.json")) {
            std::vector<std::string> ignored;
            payload.manifest = readJsonObject(cwd + L"\\install-manifest.json", "install-manifest.json", ignored);
        }
        {
            size_t at = 0;
            const JVal machine = jparse(payload.machine, at);
            const JVal* paths = jget(machine, "paths");
            const JVal* user = paths ? jget(*paths, "user_root") : nullptr;
            if (user && user->type == JVal::STR && !user->s.empty()) {
                payload.userRoot = widen(user->s);
                for (auto& c : payload.userRoot) if (c == L'/') c = L'\\';
                payload.profiles = larecompProfilesJson(payload.userRoot);
            }
        }
        for (size_t i = 0; i < errors.size(); ++i) {
            if (i) payload.error += "; ";
            payload.error += errors[i];
        }
        {
            std::lock_guard<std::mutex> lock(g_larecompMutex);
            g_larecompPending = std::make_unique<LarecompPayload>(payload);
        }
        if (!PostMessageW(g_hwnd, WM_APP_LARECOMP_DONE, 0, 0)) {
            std::lock_guard<std::mutex> lock(g_larecompMutex);
            g_larecompPending.reset();
            g_larecompRunning.store(false);
        }
    }).detach();
}

static bool saveLarecompToml(const std::string& toml) {
    if (!g_larecompMode || g_larecompExe.empty()) return false;
    return writeFileAtomic(dirOf(g_larecompExe) + L"\\larecomp.toml", toml);
}



static void startPrecachePipelines() {
    bool expected = false;
    if (!g_precacheRunning.compare_exchange_strong(expected, true)) {
        eval(precacheStatusJs({ PrecacheState::Busy, false, 0, "a precache run is already active" }));
        return;
    }
    if (gameRunning()) {
        g_precacheRunning.store(false);
        eval(precacheStatusJs({ PrecacheState::Busy, false, 0, "mcla.exe is already running" }));
        return;
    }
    eval(precacheStatusJs({ PrecacheState::Checking, false, 0, "checking installed engine" }));
    const std::wstring exe = g_mclaExe;
    const std::wstring cwd = g_gameDir;
    const std::wstring env = buildChildEnv();
    std::thread([exe, cwd, env]() {
        PrecacheReport report = precachePipelinesBlocking(exe, cwd, env, kPrecacheTimeoutMs, runEngineHeadless);
        {
            std::lock_guard<std::mutex> lock(g_precacheMutex);
            g_precachePending = std::make_unique<PrecacheReport>(report);
        }
        if (!PostMessageW(g_hwnd, WM_APP_PRECACHE_DONE, 0, 0)) {
            std::lock_guard<std::mutex> lock(g_precacheMutex);
            g_precachePending.reset();
            g_precacheRunning.store(false);
        }
    }).detach();
}

static void cleanupDevFiles(const std::wstring& gameDir) {
    std::wstring pattern = gameDir + L"\\*";
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::wstring name = fd.cFileName;
        size_t dot = name.find_last_of(L'.');
        if (dot != std::wstring::npos) {
            std::wstring ext = name.substr(dot);
            const bool devDump = name.find(L"_toc") != std::wstring::npos || name.find(L"_parsed") != std::wstring::npos ||
                name.find(L"crash_") == 0 || name.find(L"dump_") == 0;
            if (_wcsicmp(ext.c_str(), L".log") == 0 || _wcsicmp(ext.c_str(), L".pdb") == 0 ||
                _wcsicmp(ext.c_str(), L".dmp") == 0 || _wcsicmp(ext.c_str(), L".tmp") == 0 ||
                _wcsicmp(ext.c_str(), L".download") == 0 || devDump)
                DeleteFileW((gameDir + L"\\" + name).c_str());
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static bool writeSettingsJson(const std::string& json) {
    size_t p = 0;
    JVal r = jparse(json, p);
    if (r.type != JVal::OBJ) return false;
    return writeToml(r, g_ini, g_cacheDir + L"\\mcla.toml");
}

static bool applyGraphicsPreset(const std::string& preset) {
    std::string shadows = "true", ao = "true", foliage = "true", lod = "1", blur = "true";
    std::string cacheSoft = "3072", cacheHard = "3584";
    if (preset == "LOW") {
        shadows = "false"; ao = "false"; lod = "0.75"; blur = "false";
        cacheSoft = "1024"; cacheHard = "1280";
    } else if (preset == "MEDIUM") {
        ao = "false"; blur = "false"; cacheSoft = "2048"; cacheHard = "2560";
    } else if (preset != "HIGH") {
        return false;
    }
    return writeSettingsJson("{\"renderer\":{\"mcla_shadows\":" + shadows + ",\"mcla_ambient_occlusion\":" + ao +
        ",\"mcla_fullscreen_blur\":" + blur + "},\"graphics\":{\"mcla_lod_scale\":" + lod +
        ",\"mcla_foliage_impostors\":" + foliage + ",\"mcla_texture_cache_soft_mb\":" +
        cacheSoft + ",\"mcla_texture_cache_hard_mb\":" + cacheHard + "}}");
}

static bool applyControlPreset(const std::string& preset) {
    if (preset != "WASD" && preset != "XBOX") return false;
    const std::string prompts = preset == "XBOX" ? "xbox" : "auto";
    return writeSettingsJson(R"({"input":{"mcla_key_throttle":"W","mcla_key_brake":"S","mcla_key_steer_left":"A","mcla_key_steer_right":"D","mcla_button_prompts":")" + prompts + R"("}})");
}

static bool resetKeymap() {
    return writeSettingsJson(R"({"input":{
        "mcla_kb_control_style":"stick","mcla_button_prompts":"auto",
        "mcla_key_throttle":"W","mcla_key_brake":"S","mcla_key_steer_left":"A","mcla_key_steer_right":"D",
        "mcla_key_handbrake":"Space","mcla_key_nitro":"LShift","mcla_key_look_back":"K","mcla_key_cam_view":"I",
        "mcla_key_cam_left":"J","mcla_key_cam_right":"L","mcla_key_horn":"H",
        "mcla_key_dpad_up":"Up","mcla_key_dpad_down":"Down","mcla_key_dpad_left":"Left","mcla_key_dpad_right":"Right",
        "mcla_key_a":"Return","mcla_key_b":"Escape,Backspace","mcla_key_x":"C","mcla_key_y":"V",
        "mcla_key_back":"B","mcla_key_start":"Tab,P","mcla_key_left_shoulder":"Q","mcla_key_right_shoulder":"E",
        "mcla_key_left_thumb":"1","mcla_key_right_thumb":"2","mcla_key_lt":"U","mcla_key_rt":"O",
        "mcla_key_ry_up":"Numpad8","mcla_key_ry_down":"Numpad2","mcla_key_rx_left":"Numpad4","mcla_key_rx_right":"Numpad6"
    }})");
}

static void refreshSettings(bool replace = false) {
    eval("window.MCLALauncherAPI?.loadConfig(" + tomlToJson() + (replace ? ", true);" : ");"));
}

static bool backupConfig() {
    const std::wstring src = g_cacheDir + L"\\mcla.toml";
    if (!exists(src)) return false;
    std::vector<wchar_t> env(32768);
    if (GetPrivateProfileSectionW(L"env", env.data(), (DWORD)env.size(), g_ini.c_str()) == env.size() - 2) return false;
    wchar_t resolution[64] = {};
    GetPrivateProfileStringW(L"launcher", L"res", L"", resolution, _countof(resolution), g_ini.c_str());
    std::string startup = "[launcher]\r\nres=" + narrow(resolution) + "\r\n[env]\r\n";
    for (const wchar_t* entry = env.data(); *entry; entry += wcslen(entry) + 1)
        startup += narrow(entry) + "\r\n";
    return writeFileAtomic(src + L".bak.ini", startup) &&
           writeFileAtomic(src + L".bak", slurp(src));
}

static bool restoreConfig() {
    const std::wstring dst = g_cacheDir + L"\\mcla.toml";
    const std::wstring bak = dst + L".bak";
    if (!exists(bak)) return false;
    const std::wstring startup = bak + L".ini";
    if (!exists(startup)) return writeFileAtomic(dst, slurp(bak));
    std::vector<wchar_t> env(32768);
    if (GetPrivateProfileSectionW(L"env", env.data(), (DWORD)env.size(), startup.c_str()) == env.size() - 2) return false;
    wchar_t resolution[64] = {};
    GetPrivateProfileStringW(L"launcher", L"res", L"", resolution, _countof(resolution), startup.c_str());
    if (!writeFileAtomic(dst, slurp(bak))) return false;
    return WritePrivateProfileSectionW(L"env", env.data(), g_ini.c_str()) &&
           WritePrivateProfileStringW(L"launcher", L"res", resolution[0] ? resolution : nullptr, g_ini.c_str());
}

struct MsgHandler : public ICoreWebView2WebMessageReceivedEventHandler {
    ULONG ref = 1;
    virtual ~MsgHandler() = default;
    STDMETHOD(QueryInterface)(REFIID iid, void** pp) override {
        if (iid == IID_IUnknown || iid == IID_ICoreWebView2WebMessageReceivedEventHandler) { *pp = this; AddRef(); return S_OK; }
        *pp = nullptr; return E_NOINTERFACE;
    }
    STDMETHOD_(ULONG, AddRef)() override { return ++ref; }
    STDMETHOD_(ULONG, Release)() override { ULONG r = --ref; if (!r) delete this; return r; }
    STDMETHOD(Invoke)(ICoreWebView2* sender, ICoreWebView2WebMessageReceivedEventArgs* args) override {
        (void)sender;
        LPWSTR src = nullptr; bool trusted = false;
        if (SUCCEEDED(args->get_Source(&src)) && src) { trusted = wcsncmp(src, kOrigin, _countof(kOrigin) - 1) == 0; CoTaskMemFree(src); }
        if (!trusted) return S_OK;
        LPWSTR raw = nullptr; if (FAILED(args->get_WebMessageAsJson(&raw)) || !raw) return S_OK;
        std::string msg = narrow(raw); CoTaskMemFree(raw);
        size_t pos = 0; JVal root = jparse(msg, pos);
        const JVal* a = jget(root, "action");
        std::string action = (a && a->type == JVal::STR) ? a->s : "";
        const JVal* pl = jget(root, "payload");
        const auto detail = [&](const char* key) {
            const JVal* value = pl ? jget(*pl, key) : nullptr;
            return value ? value : jget(root, key);
        };
        const JVal* ex = jget(root, "extra");
        if (!ex && pl) ex = jget(*pl, "extra");
        const JVal* tm = ex ? jget(*ex, "toml") : nullptr;
        JVal none; const JVal& extraToml = tm ? *tm : none;

        // LARecomp settings have no MCLA install marker: saving and launching
        // larecomp.toml is the whole write path and must not be gated by it.
        if (action == "saveLarecomp" || action == "launchLarecomp") {
            if (!g_larecompMode) return S_OK;
            const std::string toml = (tm && tm->type == JVal::STR) ? tm->s : std::string();
            if (!saveLarecompToml(toml)) {
                eval("if(window.showToast)showToast('COULD NOT SAVE LARECOMP SETTINGS');");
                return S_OK;
            }
            if (action == "launchLarecomp") {
                const JVal* steps = ex ? jget(*ex, "steps") : nullptr;
                const JVal* prof = ex ? jget(*ex, "profile") : nullptr;
                prepareAndLaunchLarecomp(larecompStepsFrom(steps), prof && prof->type == JVal::STR ? prof->s : std::string());
            }
            return S_OK;
        }

        if (g_larecompMode && (action == "saveModlist" || action == "listMods")) {
            if (action == "saveModlist") {
                const JVal* mods = jget(root, "mods");
                if (!mods && pl) mods = jget(*pl, "mods");
                if (mods && larecompApplyModStates(*mods) > 0) eval("if(window.showToast)showToast('SOME MODS COULD NOT BE SWITCHED');");
            }
            eval("if(window.MCLALauncherAPI&&window.MCLALauncherAPI.loadMods){window.MCLALauncherAPI.loadMods(" + larecompModsJson() + ");}");
            return S_OK;
        }

        // Actions below require a recognised install. Most write settings; the
        // precache action is read-only but still needs the trusted engine.
        const bool settingsWrite = action == "optionChanged" || action == "saveConfig" || action == "restoreDefaults" ||
            action == "applyGraphicsPreset" || action == "applyControlPreset" || action == "resetKeymap" ||
            action == "saveModlist" || action == "backupConfig" || action == "restoreConfig" ||
            action == "importCareerSave" || action == "openCareerSaves" || action == "launchGame" ||
            action == "precachePipelines";
        if (settingsWrite && !checkInstall(g_gameDir, g_uiDir, false).markerValid) { eval("if(typeof mclaBadInput==='function'){mclaBadInput('locked-row')}"); return S_OK; }

        if (action == "ready") {
            eval("window.MCLALauncherAPI?.setReleaseVersion('" + std::string(kLauncherVersion) + "');");
            wchar_t lang[16] = {};
            GetPrivateProfileStringW(L"launcher", L"installLang", L"en", lang, 16, g_ini.c_str());
            eval("if(window.MCLALauncherAPI&&window.MCLALauncherAPI.setInstallLanguage){window.MCLALauncherAPI.setInstallLanguage('" + normalizeLang(narrow(lang)) + "')}");
            wchar_t fs[32] = {}, bl[32] = {}, an[8] = {}, gs[32] = {};
            GetPrivateProfileStringW(L"launcher", L"uiFontScale", L"1.18", fs, 32, g_ini.c_str());
            GetPrivateProfileStringW(L"launcher", L"uiBlur", L"8", bl, 32, g_ini.c_str());
            GetPrivateProfileStringW(L"launcher", L"uiAnim", L"1", an, 8, g_ini.c_str());
            GetPrivateProfileStringW(L"launcher", L"uiGlow", L"0.45", gs, 32, g_ini.c_str());
            eval("if(window.MCLALauncherAPI&&window.MCLALauncherAPI.loadUiPrefs){window.MCLALauncherAPI.loadUiPrefs({fontScale:" + narrow(fs) + ",blur:" + narrow(bl) + ",anim:" + std::string(an[0] == L'0' ? "0" : "1") + ",glow:" + narrow(gs) + ",drag:" + std::string(g_windowDrag ? "1" : "0") + "})}");
            eval("if(window.MCLALauncherAPI&&window.MCLALauncherAPI.setInstallSource){window.MCLALauncherAPI.setInstallSource('" + jesc(narrow(g_installSource)) + "')}");
            if (!g_installMode) adoptExistingInstall(g_gameDir, g_uiDir);
            const InstallCheck install = checkInstall(g_gameDir, g_uiDir, true);
            if (install.markerValid && install.markerNeedsRefresh) writeReadyMarker(g_gameDir, g_uiDir, false);
            eval("if(window.MCLALauncherAPI&&window.MCLALauncherAPI.loadInstallStatus){window.MCLALauncherAPI.loadInstallStatus(" + installStatusJson(g_gameDir, g_uiDir, false) + ")}");
            wchar_t cancelled[8] = {};
            GetPrivateProfileStringW(L"launcher", L"installCancelled", L"", cancelled, 8, g_ini.c_str());
            (void)cancelled;
            const bool installed = install.markerValid;
            if (installed && !g_cvarJson.empty()) eval("if(window.MCLALauncherAPI&&window.MCLALauncherAPI.loadCVars){window.MCLALauncherAPI.loadCVars(" + g_cvarJson + ");}");
            if (installed) refreshSettings(true);
            if (installed) eval("if(window.MCLALauncherAPI&&window.MCLALauncherAPI.loadMods){window.MCLALauncherAPI.loadMods(" + listModsJson() + ");}");
            if (g_larecompMode) {
                startLarecompDump();
                eval("if(window.MCLALauncherAPI&&window.MCLALauncherAPI.loadMods){window.MCLALauncherAPI.loadMods(" + larecompModsJson() + ");}");
            }
        } else if (action == "getInstallStatus") {
            eval("if(window.MCLALauncherAPI&&window.MCLALauncherAPI.loadInstallStatus){window.MCLALauncherAPI.loadInstallStatus(" + installStatusJson(g_gameDir, g_uiDir) + ")}");
        } else if (action == "setInstallLanguage") {
            const JVal* lv = detail("language");
            std::string lv2 = (lv && lv->type == JVal::STR) ? lv->s : "en";
            lv2 = normalizeLang(lv2);
            WritePrivateProfileStringW(L"launcher", L"installLang", widen(lv2).c_str(), g_ini.c_str());
        } else if (action == "chooseInstallSource") {
            BROWSEINFOW bi = {};
            bi.hwndOwner = g_hwnd;
            bi.lpszTitle = L"Select the folder that contains the game files";
            bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
            PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
            if (pidl) {
                wchar_t pth[MAX_PATH];
                BOOL ok = SHGetPathFromIDListW(pidl, pth);
                CoTaskMemFree(pidl);
                if (ok) {
                    g_installSource = pth;
                    WritePrivateProfileStringW(L"launcher", L"installSource", pth, g_ini.c_str());
                    eval("if(window.MCLALauncherAPI&&window.MCLALauncherAPI.setInstallSource){window.MCLALauncherAPI.setInstallSource('" + jesc(narrow(pth)) + "')}");
                }
            }
        } else if (action == "chooseIso") {
            wchar_t file[MAX_PATH] = {};
            OPENFILENAMEW ofn = {};
            ofn.lStructSize = sizeof(ofn);
            ofn.hwndOwner = g_hwnd;
            ofn.lpstrFilter = L"Xbox 360 ISO (*.iso)\0*.iso\0All Files (*.*)\0*.*\0";
            ofn.lpstrFile = file;
            ofn.nMaxFile = MAX_PATH;
            ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
            ofn.lpstrTitle = L"Select the game ISO";
            if (GetOpenFileNameW(&ofn)) {
                std::string error;
                if (verifyIso(file, error)) {
                    g_isoPath = file;
                    WritePrivateProfileStringW(L"launcher", L"isoPath", file, g_ini.c_str());
                    eval("if(window.MCLALauncherAPI&&window.MCLALauncherAPI.setInstallSource){window.MCLALauncherAPI.setInstallSource('" + jesc(narrow(file)) + "')}");
                } else {
                    eval("if(typeof mclaBadInput==='function'){mclaBadInput('bad-iso',\"" + jesc(error) + "\")}");
                }
            }
        } else if (action == "runInstall") {
            const JVal* sv = detail("source");
            if (sv && sv->type == JVal::STR && !sv->s.empty()) { g_installSource = widen(sv->s); WritePrivateProfileStringW(L"launcher", L"installSource", g_installSource.c_str(), g_ini.c_str()); }
            if (g_larecompMode) {
                startLarecompInstall();
                return S_OK;
            }
            std::string err;
            const bool ok = runInstall(g_installSource, g_gameDir, g_uiDir, err);
            eval("if(window.MCLALauncherAPI&&window.MCLALauncherAPI.installFinished){window.MCLALauncherAPI.installFinished(" + std::string(ok ? "true" : "false") + ",'" + jesc(err) + "')}");
            eval("if(window.MCLALauncherAPI&&window.MCLALauncherAPI.loadInstallStatus){window.MCLALauncherAPI.loadInstallStatus(" + installStatusJson(g_gameDir, g_uiDir) + ")}");
            if (ok) refreshSettings(true);
        } else if (action == "cancelInstall") {
            WritePrivateProfileStringW(L"launcher", L"installCancelled", L"1", g_ini.c_str());
        } else if (action == "setUiPrefs") {
            const JVal* f = detail("fontScale"); const JVal* b = detail("blur");
            const JVal* a = detail("anim"); const JVal* g = detail("glow"); const JVal* d = detail("drag");
            if (f) WritePrivateProfileStringW(L"launcher", L"uiFontScale", widen(f->s.empty() ? "1.18" : f->s).c_str(), g_ini.c_str());
            if (b) WritePrivateProfileStringW(L"launcher", L"uiBlur", widen(b->s.empty() ? "8" : b->s).c_str(), g_ini.c_str());
            if (a) WritePrivateProfileStringW(L"launcher", L"uiAnim", a->s == "0" ? L"0" : L"1", g_ini.c_str());
            if (g) WritePrivateProfileStringW(L"launcher", L"uiGlow", widen(g->s.empty() ? "0.45" : g->s).c_str(), g_ini.c_str());
            if (d) { g_windowDrag = d->s != "0"; WritePrivateProfileStringW(L"launcher", L"uiWindowDrag", g_windowDrag ? L"1" : L"0", g_ini.c_str()); }
        } else if (action == "logError") {
            const JVal* kv = detail("kind");
            const JVal* dv = detail("detail");
            std::string kind = (kv && kv->type == JVal::STR) ? kv->s : "unknown";
            std::string detail = (dv && dv->type == JVal::STR) ? dv->s : "";
            char stamp[32]; time_t now = time(nullptr);
            std::tm tm{}; gmtime_s(&tm, &now);
            strftime(stamp, sizeof stamp, "%Y-%m-%dT%H:%M:%SZ", &tm);
            std::string line = std::string(stamp) + "\t" + kind + "\t" + jesc(detail) + "\r\n";
            HANDLE h = CreateFileW((g_dir + L"\\launcher_errors.log").c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (h != INVALID_HANDLE_VALUE) { DWORD n = 0; WriteFile(h, line.data(), (DWORD)line.size(), &n, nullptr); CloseHandle(h); }
        } else if (action == "backupConfig") {
            eval("if(typeof showToast==='function'){showToast('BACKUP " + std::string(backupConfig() ? "SAVED" : "FAILED") + "')}");
        } else if (action == "restoreConfig") {
            const bool ok = restoreConfig();
            eval("if(typeof showToast==='function'){showToast('RESTORE " + std::string(ok ? "DONE" : "FAILED") + "')}");
            if (ok) refreshSettings(true);
        } else if (action == "checkUpdate") {
            eval("window.MCLALauncherAPI?.checkUpdate();");
        } else if (action == "importCareerSave") {
            importCareerSave();
        } else if (action == "openCareerSaves") {
            const auto root = careerSaveRoot();
            std::error_code ec;
            std::filesystem::create_directories(root, ec);
            if (!ec) openFolder(root.wstring());
            else eval("showToast('COULD NOT OPEN CAREER SAVES');");
        } else if (action == "openReleases") {
            const auto result = ShellExecuteW(g_hwnd, L"open", L"https://github.com/3bdull4h2008/mcla-launcher/releases", nullptr, nullptr, SW_SHOWNORMAL);
            if (reinterpret_cast<INT_PTR>(result) <= 32) eval("showToast('COULD NOT OPEN GITHUB RELEASES');");
        } else if (action == "resetKeymap") {
            const bool ok = resetKeymap();
            if (ok) refreshSettings();
            eval(ok ? "showToast('KEYMAP RESET');" : "showToast('KEYMAP RESET FAILED');");
        } else if (action == "applyGraphicsPreset" || action == "applyControlPreset") {
            const JVal* pv = detail("preset");
            const std::string preset = (pv && pv->type == JVal::STR) ? pv->s : "";
            if (preset == "CUSTOM") return S_OK;
            const bool ok = action == "applyGraphicsPreset" ? applyGraphicsPreset(preset) : applyControlPreset(preset);
            refreshSettings();
            eval(ok ? "showToast('PRESET APPLIED');" : "showToast('PRESET FAILED');");
        } else if (action == "dragWindow") {
            if (!g_windowDrag) return S_OK;
            ReleaseCapture(); SendMessageW(g_hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        } else if (action == "precachePipelines") {
            startPrecachePipelines();
        } else if (action == "launchGame") {
            if (writeToml(extraToml, g_ini, g_cacheDir + L"\\mcla.toml")) launchGame();
            else eval("showToast('COULD NOT SAVE SETTINGS');");
        } else if (action == "saveConfig" || action == "optionChanged" || action == "restoreDefaults") {
            if (!writeToml(extraToml, g_ini, g_cacheDir + L"\\mcla.toml")) eval("showToast('COULD NOT SAVE SETTINGS');");
        } else if (action == "listMods") {
            eval("if(window.MCLALauncherAPI&&window.MCLALauncherAPI.loadMods){window.MCLALauncherAPI.loadMods(" + listModsJson() + ");}");
        } else if (action == "saveModlist") {
            const JVal* mods = jget(root, "mods");
            if (!mods && pl) mods = jget(*pl, "mods");
            if (mods) saveModlistFromJson(*mods);
        } else if (action == "openModsFolder") {
            const std::wstring md = resolveModsDir();
            CreateDirectoryW(md.c_str(), nullptr);
            openFolder(md);
        } else if (action == "browseFiles") {
            openFolder(g_gameDir);
        } else if (action == "changeGameDir") {
            BROWSEINFOW bi = {};
            bi.hwndOwner = g_hwnd;
            bi.lpszTitle = L"Select the folder that contains mcla.exe";
            bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
            PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
            if (pidl) {
                wchar_t pth[MAX_PATH];
                BOOL ok = SHGetPathFromIDListW(pidl, pth);
                CoTaskMemFree(pidl);
                if (ok && (hasGame(pth) || hasLarecomp(pth))) {
                    wchar_t full[MAX_PATH];
                    GetFullPathNameW(pth, MAX_PATH, full, nullptr);
                    g_gameDir = full;
                    g_mclaExe = g_gameDir + L"\\mcla.exe";
                    g_larecompExe = g_gameDir + L"\\larecomp.exe";
                    g_larecompMode = exists(g_larecompExe);
                    g_cacheDir = g_gameDir + L"\\cache";
                    CreateDirectoryW(g_cacheDir.c_str(), nullptr);
                    WritePrivateProfileStringW(L"launcher", L"gameDir", full, g_ini.c_str());
                    adoptExistingInstall(g_gameDir, g_uiDir);
                    eval("if(window.MCLALauncherAPI&&window.MCLALauncherAPI.loadInstallStatus){window.MCLALauncherAPI.loadInstallStatus(" + installStatusJson(g_gameDir, g_uiDir) + ")}");
                    refreshSettings(true);
                    eval("if(window.MCLALauncherAPI&&window.MCLALauncherAPI.loadMods){window.MCLALauncherAPI.loadMods(" + listModsJson() + ");}");
                    eval("if(window.showToast)window.showToast('GAME FOLDER UPDATED');");
                } else {
                    MessageBoxW(g_hwnd, L"mcla.exe was not found in the selected folder.", L"MCLA Launcher", MB_ICONWARNING);
                }
            }
        } else if (action == "openLogs") {
            openFolder(g_cacheDir);
        } else if (action == "minimizeWindow") {
            ShowWindow(g_hwnd, SW_MINIMIZE);
        } else if (action == "exitLauncher") {
            PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
        }
        return S_OK;
    }
};

struct NavHandler : public ICoreWebView2NavigationCompletedEventHandler {
    ULONG ref = 1;
    virtual ~NavHandler() = default;
    STDMETHOD(QueryInterface)(REFIID iid, void** pp) override {
        if (iid == IID_IUnknown || iid == IID_ICoreWebView2NavigationCompletedEventHandler) { *pp = this; AddRef(); return S_OK; }
        *pp = nullptr; return E_NOINTERFACE;
    }
    STDMETHOD_(ULONG, AddRef)() override { return ++ref; }
    STDMETHOD_(ULONG, Release)() override { ULONG r = --ref; if (!r) delete this; return r; }
    STDMETHOD(Invoke)(ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs*) override {
        eval("document.documentElement.classList.add('transparent-window');document.body.classList.add('transparent-window');");
        if (g_controller) g_controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
        return S_OK;
    }
};

struct ControllerHandler : public ICoreWebView2CreateCoreWebView2ControllerCompletedHandler {
    ULONG ref = 1;
    virtual ~ControllerHandler() = default;
    STDMETHOD(QueryInterface)(REFIID iid, void** pp) override {
        if (iid == IID_IUnknown || iid == IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler) { *pp = this; AddRef(); return S_OK; }
        *pp = nullptr; return E_NOINTERFACE;
    }
    STDMETHOD_(ULONG, AddRef)() override { return ++ref; }
    STDMETHOD_(ULONG, Release)() override { ULONG r = --ref; if (!r) delete this; return r; }
    STDMETHOD(Invoke)(HRESULT hr, ICoreWebView2Controller* controller) override {
        if (FAILED(hr) || !controller) { wv2Fail(FAILED(hr) ? hr : E_FAIL); return S_OK; }
        g_controller = controller;
        g_controller->put_IsVisible(TRUE);
        g_controller->get_CoreWebView2(&g_web);
        if (!g_web) { wv2Fail(E_FAIL); return S_OK; }

        ComPtr<ICoreWebView2Controller3> c3;
        if (SUCCEEDED(g_controller.As(&c3))) {
            c3->put_BoundsMode(COREWEBVIEW2_BOUNDS_MODE_USE_RAW_PIXELS);
            c3->put_ShouldDetectMonitorScaleChanges(TRUE);
            c3->put_DefaultBackgroundColor({ 0, 0, 0, 0 });
        }
        ComPtr<ICoreWebView2Settings> st;
        if (SUCCEEDED(g_web->get_Settings(&st))) {
#ifndef MCLA_DEBUG
            st->put_AreDevToolsEnabled(FALSE);
#endif
            st->put_AreDefaultContextMenusEnabled(FALSE);
        }

        MsgHandler* mh = new MsgHandler(); g_web->add_WebMessageReceived(mh, nullptr); mh->Release();
        NavHandler* nh = new NavHandler(); g_web->add_NavigationCompleted(nh, nullptr); nh->Release();

        g_web->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
            [](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* a) -> HRESULT {
                LPWSTR u = nullptr; bool ok = false;
                if (SUCCEEDED(a->get_Uri(&u)) && u) { ok = wcsncmp(u, kOrigin, _countof(kOrigin) - 1) == 0; CoTaskMemFree(u); }
                if (!ok) a->put_Cancel(TRUE);
                return S_OK;
            }).Get(), nullptr);
        g_web->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
            [](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* a) -> HRESULT { a->put_Handled(TRUE); return S_OK; }).Get(), nullptr);
        ComPtr<ICoreWebView2_3> w3;
        if (SUCCEEDED(g_web.As(&w3))) w3->SetVirtualHostNameToFolderMapping(L"mcla.launcher", g_uiDir.c_str(), COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY_CORS);
        RECT r; GetClientRect(g_hwnd, &r); g_controller->SetBoundsAndZoomFactor(r, g_zoom);
        std::wstring url=L"https://mcla.launcher/index.html?transparent=1";
    wchar_t tabName[64];
    if (GetEnvironmentVariableW(L"MCLA_LAUNCHER_TAB",tabName,64)>0) url+=L"&tab="+std::wstring(tabName);
    g_web->Navigate(url.c_str());
        g_controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
        return S_OK;
    }
};

struct EnvHandler : public ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler {
    ULONG ref = 1;
    virtual ~EnvHandler() = default;
    STDMETHOD(QueryInterface)(REFIID iid, void** pp) override {
        if (iid == IID_IUnknown || iid == IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler) { *pp = this; AddRef(); return S_OK; }
        *pp = nullptr; return E_NOINTERFACE;
    }
    STDMETHOD_(ULONG, AddRef)() override { return ++ref; }
    STDMETHOD_(ULONG, Release)() override { ULONG r = --ref; if (!r) delete this; return r; }
    STDMETHOD(Invoke)(HRESULT hr, ICoreWebView2Environment* env) override {
        if (FAILED(hr) || !env) { wv2Fail(FAILED(hr) ? hr : E_FAIL); return S_OK; }
        ControllerHandler* ch = new ControllerHandler();
        HRESULT h2 = env->CreateCoreWebView2Controller(g_hwnd, ch); ch->Release();
        if (FAILED(h2)) wv2Fail(h2);
        return S_OK;
    }
};

static bool resolveGameDir() {
    wchar_t buf[MAX_PATH] = {}, src[MAX_PATH] = {}, iso[MAX_PATH] = {}, lang[16] = {}, drag[8] = {};
    GetPrivateProfileStringW(L"launcher", L"gameDir", L"", buf, MAX_PATH, g_ini.c_str());
    GetPrivateProfileStringW(L"launcher", L"installSource", L"", src, MAX_PATH, g_ini.c_str());
    GetPrivateProfileStringW(L"launcher", L"isoPath", L"", iso, MAX_PATH, g_ini.c_str());
    GetPrivateProfileStringW(L"launcher", L"installLang", L"en", lang, 16, g_ini.c_str());
    GetPrivateProfileStringW(L"launcher", L"uiWindowDrag", L"1", drag, 8, g_ini.c_str());
    g_windowDrag = drag[0] != L'0';
    g_installSource = src;
    g_isoPath = iso;
    std::wstring cand[] = {
        buf,
        g_dir,
        dirOf(g_dir) + L"\\..\\mcla pc\\build",
        g_dir + L"\\..\\..\\mcla pc\\build",
        dirOf(g_dir) + L"\\build",
        dirOf(g_dir)
    };
    for (auto& c : cand) {
        if (!c.empty() && (hasGame(c) || hasLarecomp(c))) {
            wchar_t full[MAX_PATH];
            GetFullPathNameW(c.c_str(), MAX_PATH, full, nullptr);
            g_gameDir = full;
            WritePrivateProfileStringW(L"launcher", L"gameDir", full, g_ini.c_str());
            return true;
        }
    }
    const std::wstring fallback = buf[0] ? std::wstring(buf) : g_dir;
    g_gameDir = fallback;
    g_installMode = !hasLarecomp(fallback);
    return true;
}

static void LayoutLauncher(HWND h, UINT dpi, HMONITOR monitor, const RECT* suggested = nullptr) {
    g_dpi = dpi ? dpi : GetDpiForWindow(h);
    const int wantedW = MulDiv(WIN_W, (int)g_dpi, 96);
    const int wantedH = MulDiv(WIN_H, (int)g_dpi, 96);

    MONITORINFO mi{}; mi.cbSize = sizeof(mi);
    RECT work{};
    if (monitor && GetMonitorInfoW(monitor, &mi)) {
        work = mi.rcWork;
    } else {
        work.left = work.top = 0;
        work.right = GetSystemMetrics(SM_CXSCREEN);
        work.bottom = GetSystemMetrics(SM_CYSCREEN);
    }
    const int workLeft = (int)work.left, workTop = (int)work.top;
    const int availW = std::max(1, (int)work.right - workLeft);
    const int availH = std::max(1, (int)work.bottom - workTop);

    g_zoom = std::min(1.0, std::min(availW / (double)wantedW, availH / (double)wantedH));
    g_w = std::max(1, (int)std::lround(wantedW * g_zoom));
    g_h = std::max(1, (int)std::lround(wantedH * g_zoom));
    int x = suggested ? (int)suggested->left : workLeft + (availW - g_w) / 2;
    int y = suggested ? (int)suggested->top : workTop + (availH - g_h) / 2;
    x = std::max(workLeft, std::min(x, workLeft + availW - g_w));
    y = std::max(workTop, std::min(y, workTop + availH - g_h));
    SetWindowPos(h, nullptr, x, y, g_w, g_h, SWP_NOZORDER | SWP_NOACTIVATE);

    const RECT bounds{0, 0, g_w, g_h};
    if (g_controller) g_controller->SetBoundsAndZoomFactor(bounds, g_zoom);
}

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_SIZE:
        if (w != SIZE_MINIMIZED && g_controller) {
            RECT r; GetClientRect(h, &r); g_controller->SetBoundsAndZoomFactor(r, g_zoom);
        }
        return 0;
    case WM_DPICHANGED: {
        const RECT* suggested = reinterpret_cast<const RECT*>(l);
        HMONITOR target = MonitorFromRect(suggested, MONITOR_DEFAULTTONEAREST);
        LayoutLauncher(h, HIWORD(w), target, suggested);
        return 0;
    }
    case WM_NCHITTEST: {

        POINT p{ (short)LOWORD(l), (short)HIWORD(l) }; ScreenToClient(h, &p);
        const double cssToPhysical = g_dpi / 96.0 * g_zoom;
        const int dragH = (int)std::lround(24 * cssToPhysical);
        const int controlsW = (int)std::lround(80 * cssToPhysical);
        if (g_windowDrag && p.y >= 0 && p.y < dragH && p.x < g_w - controlsW) return HTCAPTION;
        return HTCLIENT;
    }
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: {
        {
            std::lock_guard<std::mutex> lock(g_precacheMutex);
            g_precachePending.reset();
        }
        g_precacheRunning.store(false);
        {
            std::lock_guard<std::mutex> lock(g_larecompMutex);
            g_larecompPending.reset();
        }
        g_larecompRunning.store(false);
        PostQuitMessage(0);
        return 0;
    }
    case WM_APP_LARECOMP_DONE: {
        std::unique_ptr<LarecompPayload> payload;
        {
            std::lock_guard<std::mutex> lock(g_larecompMutex);
            payload = std::move(g_larecompPending);
        }
        g_larecompRunning.store(false);
        if (payload) {
            g_larecompUserRoot = payload->userRoot;
            eval(larecompLoadJs(*payload));
        }
        return 0;
    }
    case WM_APP_LARECOMP_JS: {
        std::vector<std::string> queue;
        {
            std::lock_guard<std::mutex> lock(g_larecompJsMutex);
            queue.swap(g_larecompJs);
        }
        for (const std::string& js : queue) eval("if(window.MCLALauncherAPI&&window.MCLALauncherAPI.larecompSetup){" + js + "}");
        return 0;
    }
    case WM_APP_PRECACHE_DONE: {
        std::unique_ptr<PrecacheReport> report;
        {
            std::lock_guard<std::mutex> lock(g_precacheMutex);
            report = std::move(g_precachePending);
        }
        g_precacheRunning.store(false);
        if (report) eval(precacheStatusJs(*report));
        return 0;
    }
    }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, PWSTR, int) {

    if (wcsstr(GetCommandLineW(), L"--selftest")) return selfTest();
    if (wcsstr(GetCommandLineW(), L"--extract-test")) {
        wchar_t isoBuf[32768] = L"", dstBuf[32768] = L"";
        size_t isoLen = 0, dstLen = 0;
        _wgetenv_s(&isoLen, isoBuf, _countof(isoBuf), L"MCLA_TEST_ISO");
        _wgetenv_s(&dstLen, dstBuf, _countof(dstBuf), L"MCLA_TEST_DEST");
        const wchar_t* iso = isoLen ? isoBuf : nullptr;
        const wchar_t* dst = dstLen ? dstBuf : nullptr;
        if (!iso || !dst) return 2;
        std::string err;
        bool ok = extractIso(iso, dst, err);
        if (!ok) {
            wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp);
            std::ofstream o(std::wstring(tmp) + L"mcla_extract_err.txt", std::ios::binary);
            o << err;
            fprintf(stderr, "EXTRACT_ERROR: %s\n", err.c_str());
            return 3;
        }
        return 0;
    }
    if (wcsstr(GetCommandLineW(), L"--install-cli")) {
        wchar_t isoBuf[32768] = L"", dstBuf[32768] = L"";
        size_t isoLen = 0, dstLen = 0;
        _wgetenv_s(&isoLen, isoBuf, _countof(isoBuf), L"MCLA_ISO");
        _wgetenv_s(&dstLen, dstBuf, _countof(dstBuf), L"MCLA_GAME_DIR");
        const wchar_t* iso = isoLen ? isoBuf : nullptr;
        const wchar_t* dst = dstLen ? dstBuf : nullptr;
        if (!iso || !dst) return 2;
        g_gameDir = dst;
        g_ini = g_gameDir + L"\\mcla_launcher.ini";
        g_cacheDir = g_gameDir + L"\\cache";
        g_isoPath = iso;
        std::string err;
        if (!verifyIso(g_isoPath, err)) { fprintf(stderr, "ISO: %s\n", err.c_str()); return 3; }
        if (!ensureEngine(g_gameDir, err)) { fprintf(stderr, "ENGINE: %s\n", err.c_str()); return 5; }
        if (!extractIso(iso, g_gameDir, err)) { fprintf(stderr, "ISO: %s\n", err.c_str()); return 3; }
        if (!writeReadyMarker(g_gameDir, L"")) { fprintf(stderr, "MARKER failed\n"); return 4; }
        cleanupDevFiles(g_gameDir);
        return 0;
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    wchar_t p[MAX_PATH]; GetModuleFileNameW(nullptr, p, MAX_PATH);
    g_dir = dirOf(p);
    g_ini = g_dir + L"\\mcla_launcher.ini";
    if (!resolveGameDir()) return 0;
    if (g_installMode) SetEnvironmentVariableW(L"MCLA_INSTALL_MODE", L"1");
    if (!exists(g_ini) && exists(g_gameDir + L"\\mcla_launcher.ini")) g_ini = g_gameDir + L"\\mcla_launcher.ini";
    g_mclaExe = g_gameDir + L"\\mcla.exe";
    g_larecompExe = g_gameDir + L"\\larecomp.exe";
    g_larecompMode = exists(g_larecompExe);
    dumpCVars();
    const std::wstring ud = ensureBundledResources(hi);
    g_uiDir = ud + L"\\ui";
    g_cacheDir = g_gameDir + L"\\cache"; CreateDirectoryW(g_cacheDir.c_str(), nullptr);

    WNDCLASSW wc = {}; wc.lpfnWndProc = WndProc; wc.hInstance = hi; wc.lpszClassName = L"MclaLauncherWv2";
    wc.hIcon = LoadIconW(hi, MAKEINTRESOURCE(101));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassW(&wc);

    HWND foreground = GetForegroundWindow();
    HMONITOR monitor = foreground ? MonitorFromWindow(foreground, MONITOR_DEFAULTTONEAREST)
                                  : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO target{}; target.cbSize = sizeof(target);
    POINT probe{0, 0};
    if (GetMonitorInfoW(monitor, &target)) probe = { target.rcWork.left + 8, target.rcWork.top + 8 };
    g_hwnd = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName,
                             L"Midnight Club: Los Angeles — Launcher", WS_POPUP,
                             probe.x, probe.y, 1, 1, nullptr, nullptr, hi, nullptr);
    if (!g_hwnd) return (int)GetLastError();
    MARGINS margins = { -1, -1, -1, -1 };
    DwmExtendFrameIntoClientArea(g_hwnd, &margins);
    LayoutLauncher(g_hwnd, GetDpiForWindow(g_hwnd), monitor);
    ShowWindow(g_hwnd, SW_SHOW); UpdateWindow(g_hwnd);

    HMODULE loader = LoadLibraryW((ud + L"\\WebView2Loader.dll").c_str());
    if (!loader) { MessageBoxW(nullptr, L"Cannot load bundled WebView2Loader.dll", L"MCLA Launcher", MB_ICONERROR); return 1; }
    auto createEnv = (CreateWebView2EnvironmentFn)GetProcAddress(loader, "CreateCoreWebView2EnvironmentWithOptions");
    if (!createEnv) { MessageBoxW(nullptr, L"WebView2 loader entry point missing", L"MCLA Launcher", MB_ICONERROR); return 1; }
    EnvHandler* eh = new EnvHandler();
    HRESULT hr = createEnv(GUID_NULL, ud.c_str(), nullptr, eh);
    eh->Release();
    if (FAILED(hr)) wv2Fail(hr);

    MSG msg; while (GetMessageW(&msg, nullptr, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    if (g_controller) g_controller->Close();
    g_web.Reset(); g_controller.Reset();
    CoUninitialize();
    return g_exit;
}
