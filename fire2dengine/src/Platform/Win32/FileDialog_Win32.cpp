#include "Fire2D/Platform/FileDialog.h"
#include "Fire2D/Platform/Window.h"
#include "Fire2D/Core/Log.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shobjidl.h>


#include <cstdio>
#include <thread>

// Windows: Common Item Dialog (IFileOpenDialog, Vista+). Shell-диалогу нужен
// однопоточный COM apartment (STA); если поток уже в MTA, диалог показывается
// на временном STA-потоке.
namespace Fire2D::Platform {

namespace {

std::wstring Widen(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

std::string Narrow(const wchar_t* w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string s((size_t)n - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    return s;
}

std::string HResultText(HRESULT hr) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "0x%08lX", (unsigned long)hr);
    return buf;
}

// Сам диалог; COM на этом потоке уже инициализирован в STA.
FileDialogResult ShowOpenDialog(const OpenFileDialogDesc& desc, HWND owner, std::string& path,
                                bool pickFolders) {
    IFileOpenDialog* dialog = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog));
    if (FAILED(hr)) {
        FIRE2D_ERROR("OpenFileDialog: CoCreateInstance(FileOpenDialog) failed, " + HResultText(hr));
        return FileDialogResult::Failed;
    }

    // FOS_NOCHANGEDIR: диалог иначе меняет текущий каталог процесса.
    DWORD options = 0;
    dialog->GetOptions(&options);
    options |= FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR;
    options |= pickFolders ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST;
    dialog->SetOptions(options);

    if (!desc.title.empty())
        dialog->SetTitle(Widen(desc.title).c_str());

    std::vector<std::wstring> names, specs;
    names.reserve(desc.filters.size());
    specs.reserve(desc.filters.size());
    for (const FileDialogFilter& f : desc.filters) {
        names.push_back(Widen(f.name));
        specs.push_back(Widen(f.patterns));
    }
    std::vector<COMDLG_FILTERSPEC> types;
    for (size_t i = 0; i < names.size(); ++i)
        types.push_back({ names[i].c_str(), specs[i].c_str() });
    if (!types.empty()) {
        dialog->SetFileTypes((UINT)types.size(), types.data());
        dialog->SetFileTypeIndex(1);
    }

    if (!desc.defaultDirectory.empty()) {
        IShellItem* folder = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName(Widen(desc.defaultDirectory).c_str(), nullptr, IID_PPV_ARGS(&folder)))) {
            dialog->SetDefaultFolder(folder);
            folder->Release();
        }
    }

    FileDialogResult result = FileDialogResult::Cancelled;
    hr = dialog->Show(owner);
    if (SUCCEEDED(hr)) {
        result = FileDialogResult::Failed;
        IShellItem* item = nullptr;
        if (SUCCEEDED(hr = dialog->GetResult(&item))) {
            PWSTR name = nullptr;
            if (SUCCEEDED(hr = item->GetDisplayName(SIGDN_FILESYSPATH, &name))) {
                path = Narrow(name);
                CoTaskMemFree(name);
                result = FileDialogResult::Selected;
            }
            item->Release();
        }
        if (result == FileDialogResult::Failed)
            FIRE2D_ERROR("OpenFileDialog: cannot read the chosen file, " + HResultText(hr));
    } else if (hr != HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
        FIRE2D_ERROR("OpenFileDialog: Show failed, " + HResultText(hr));
        result = FileDialogResult::Failed;
    }
    dialog->Release();
    return result;
}

} // namespace

FileDialogResult OpenFileDialog(const OpenFileDialogDesc& desc, std::string& path) {
    HWND owner = nullptr;
    if (desc.owner)
        owner = static_cast<HWND>(desc.owner->NativeWindowHandle());

    std::string chosen;
    FileDialogResult result = FileDialogResult::Failed;
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (SUCCEEDED(init)) {
        result = ShowOpenDialog(desc, owner, chosen, false);
        CoUninitialize();
    } else if (init == RPC_E_CHANGED_MODE) {
        // Поток в MTA: диалог на своём STA-потоке. Без owner'а - модальность
        // шлёт owner'у сообщения синхронно, а его поток ждёт здесь (deadlock).
        std::thread([&] {
            const HRESULT sta = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            if (FAILED(sta)) {
                FIRE2D_ERROR("OpenFileDialog: CoInitializeEx failed, " + HResultText(sta));
                return;
            }
            result = ShowOpenDialog(desc, nullptr, chosen, false);
            CoUninitialize();
        }).join();
    } else {
        FIRE2D_ERROR("OpenFileDialog: CoInitializeEx failed, " + HResultText(init));
    }

    if (result == FileDialogResult::Selected)
        path = std::move(chosen);
    return result;
}

FileDialogResult PickFolderDialog(const OpenFileDialogDesc& desc, std::string& path) {
    HWND owner = nullptr;
    if (desc.owner)
        owner = static_cast<HWND>(desc.owner->NativeWindowHandle());

    std::string chosen;
    FileDialogResult result = FileDialogResult::Failed;
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (SUCCEEDED(init)) {
        result = ShowOpenDialog(desc, owner, chosen, true);
        CoUninitialize();
    } else if (init == RPC_E_CHANGED_MODE) {
        std::thread([&] {
            const HRESULT sta = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            if (FAILED(sta)) {
                FIRE2D_ERROR("PickFolderDialog: CoInitializeEx failed, " + HResultText(sta));
                return;
            }
            result = ShowOpenDialog(desc, nullptr, chosen, true);
            CoUninitialize();
        }).join();
    } else {
        FIRE2D_ERROR("PickFolderDialog: CoInitializeEx failed, " + HResultText(init));
    }

    if (result == FileDialogResult::Selected)
        path = std::move(chosen);
    return result;
}

bool HasFileDialogs() { return true; }

} // namespace Fire2D::Platform
