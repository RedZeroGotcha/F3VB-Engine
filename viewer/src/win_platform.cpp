#include "win_platform.h"

#include <GL/gl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <cstdio>
#include <cstring>

namespace f3v {

std::wstring widen(const std::string& s) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &w[0], n);
    return w;
}

std::string narrow(const std::wstring& w) {
    if (w.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<std::size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), &s[0], n, nullptr, nullptr);
    return s;
}

std::string exe_dir_utf8() {
    wchar_t b[32768] = {0};
    GetModuleFileNameW(nullptr, b, 32767);
    std::wstring s = b;
    const std::size_t p = s.find_last_of(L"\\/");
    return narrow(p == std::wstring::npos ? std::wstring(L".") : s.substr(0, p));
}

std::vector<std::string> command_line_args() {
    std::vector<std::string> out;
    int n = 0;
    LPWSTR* a = CommandLineToArgvW(GetCommandLineW(), &n);
    if (!a) return out;
    for (int i = 1; i < n; ++i) out.push_back(narrow(a[i]));
    LocalFree(a);
    return out;
}

void set_command_line(int, char**) {}

std::string env_utf8(const char* name) {
    wchar_t b[32768] = {0};
    return GetEnvironmentVariableW(widen(name).c_str(), b, 32767) > 0 ? narrow(b) : std::string();
}

std::string pick_folder(HWND owner, const std::wstring& title, const std::string& start) {
    std::string result;
    const HRESULT hr_init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    IFileOpenDialog* dlg = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileOpenDialog, reinterpret_cast<void**>(&dlg)))) {
        DWORD opts = 0;
        dlg->GetOptions(&opts);
        dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
        dlg->SetTitle(title.c_str());
        dlg->SetOkButtonLabel(title.find(L"escolha a pasta") != std::wstring::npos ? L"Usar esta pasta" : L"Use this folder");       // o titulo ja vem no idioma do jogo
        if (!start.empty()) {
            IShellItem* folder = nullptr;
            if (SUCCEEDED(SHCreateItemFromParsingName(widen(start).c_str(), nullptr, IID_IShellItem, reinterpret_cast<void**>(&folder)))) { dlg->SetFolder(folder); folder->Release(); }
        }
        if (SUCCEEDED(dlg->Show(owner))) {
            IShellItem* item = nullptr;
            if (SUCCEEDED(dlg->GetResult(&item))) {
                PWSTR path = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) { result = narrow(path); CoTaskMemFree(path); }
                item->Release();
            }
        }
        dlg->Release();
    } else {
        // Windows muito antigo: seletor classico
        BROWSEINFOW bi;
        std::memset(&bi, 0, sizeof bi);
        bi.hwndOwner = owner;
        bi.lpszTitle = title.c_str();
        bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
        LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
        if (pidl) {
            wchar_t b[MAX_PATH] = {0};
            if (SHGetPathFromIDListW(pidl, b)) result = narrow(b);
            CoTaskMemFree(pidl);
        }
    }
    if (SUCCEEDED(hr_init)) CoUninitialize();
    return result;
}

bool KeyValueFile::load(const std::string& path) {
    values.clear();
    FILE* f = _wfopen(widen(path).c_str(), L"rb");
    if (!f) return false;
    std::string text;
    char buf[4096];
    std::size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, n);
    std::fclose(f);
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) text.erase(0, 3);
    std::size_t pos = 0;
    while (pos < text.size()) {
        std::size_t e = text.find('\n', pos);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(pos, e - pos);
        pos = e + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty() || line[0] == ';' || line[0] == '#' || line[0] == '[') continue;
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        while (!k.empty() && k.back() == ' ') k.pop_back();
        while (!v.empty() && v.front() == ' ') v.erase(v.begin());
        values[k] = v;
    }
    return true;
}

bool KeyValueFile::save(const std::string& path, const std::string& header) const {
    FILE* f = _wfopen(widen(path).c_str(), L"wb");
    if (!f) return false;
    std::fputs(header.c_str(), f);
    for (const auto& kv : values) std::fprintf(f, "%s=%s\r\n", kv.first.c_str(), kv.second.c_str());
    std::fclose(f);
    return true;
}

float KeyValueFile::getf(const std::string& k, float def) const {
    const auto it = values.find(k);
    if (it == values.end() || it->second.empty()) return def;
    return static_cast<float>(std::atof(it->second.c_str()));
}

// v23.6: as funcoes do OpenGL (pixel format com MSAA, contexto 4.6, extensoes) sairam junto com o backend OpenGL.

}  // namespace f3v
