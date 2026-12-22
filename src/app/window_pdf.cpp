// src/app/window_pdf.cpp - a datasheet chosen and read: its bytes, and its text page by page from Windows' own PDF
// reader (the filter that Windows Search uses), which is part of Windows 10 and 11.
#include "window.h"

#include "render_internal.h"  // wide()

#include <filter.h>
#include <filterr.h>
#include <shlwapi.h>
#include <shobjidl.h>

#include <filesystem>
#include <fstream>
#include <sstream>

namespace ohm {

namespace {

using Microsoft::WRL::ComPtr;

/// One piece of text is one page; a page without any is an empty piece, so the numbers fit.
std::vector<std::string> pagesOf(const std::string& bytes) {
    static const CLSID kPdfFilter = { 0x6C337B26, 0x3E38, 0x4F98, { 0x81, 0x3B, 0xFB, 0xA1, 0x8B, 0xAB, 0x64, 0xF5 } };
    std::vector<std::string> pages;
    ComPtr<IFilter> filter;
    ComPtr<IPersistStream> load;
    ComPtr<IStream> stream;
    stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(bytes.data()), static_cast<UINT>(bytes.size())));
    ULONG flags = 0;
    if (stream == nullptr || FAILED(CoCreateInstance(kPdfFilter, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&filter))) || FAILED(filter.As(&load)) || FAILED(load->Load(stream.Get())) ||
        FAILED(filter->Init(IFILTER_INIT_CANON_PARAGRAPHS | IFILTER_INIT_HARD_LINE_BREAKS, 0, nullptr, &flags))) return pages;
    STAT_CHUNK chunk = {};
    size_t all = 0;
    for (int bad = 0; bad < 20 && pages.size() < 20000 && all < 50000000;) {
        const HRESULT h = filter->GetChunk(&chunk);
        if (h == FILTER_E_END_OF_CHUNKS) break;
        if (FAILED(h)) {
            ++bad;
            continue;
        }
        if ((chunk.flags & CHUNK_TEXT) == 0) continue;
        std::wstring text;
        for (;;) {
            wchar_t piece[4096];
            ULONG n = 4095;
            const HRESULT got = filter->GetText(&n, piece);
            if (FAILED(got)) break;
            text.append(piece, std::min<ULONG>(n, 4095));
            if (got == FILTER_S_LAST_TEXT) break;
        }
        while (!text.empty() && (text.back() == 0 || iswspace(text.back()))) text.pop_back();
        for (wchar_t& c : text)
            if (c == 0) c = L' ';
        pages.push_back(toUtf8(text));
        all += pages.back().size();
    }
    return pages;
}

}  // namespace

Datasheet readDatasheet(const std::wstring& path) {
    const std::filesystem::path file(path);
    Datasheet d;
    d.name = toUtf8(file.filename().wstring());
    std::error_code ec;
    const uintmax_t size = std::filesystem::file_size(file, ec);
    if (ec) return d.error = d.name + " cannot be read", d;
    if (size > 200u << 20) return d.error = d.name + " is larger than 200 MB: that is no datasheet", d;
    std::ifstream in(file, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    d.bytes = s.str();
    if (d.bytes.substr(0, 1024).find("%PDF-") == std::string::npos) return d.bytes.clear(), d.error = d.name + " is not a PDF", d;
    d.pages = pagesOf(d.bytes);
    return d;
}

Datasheet Window::askDatasheet() {
    ComPtr<IFileOpenDialog> dlg;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return {};
    const COMDLG_FILTERSPEC filters[] = { { L"Datasheets (*.pdf)", L"*.pdf" } };
    dlg->SetFileTypes(1, filters);
    dlg->SetTitle(L"Choose the datasheet");
    if (FAILED(dlg->Show(hwnd_))) return {};
    ComPtr<IShellItem> item;
    PWSTR path = nullptr;
    if (FAILED(dlg->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) return {};
    const std::wstring file(path);
    CoTaskMemFree(path);
    return readDatasheet(file);
}

}  // namespace ohm
