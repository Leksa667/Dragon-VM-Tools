#pragma once
#include "core.hpp"
#include <functional>
#include <string>
#include <vector>

namespace dvm {

struct OsImage {
    std::wstring name;
    std::wstring os;
    std::wstring base_url;
    std::wstring checksums;
    std::wstring prefix;
    std::wstring suffix;
    std::wstring direct_url;
    std::wstring direct_name;
    std::wstring page;
    unsigned approx_gb = 0;
    bool downloadable() const { return !checksums.empty() || !direct_url.empty(); }
};

struct ResolvedImage {
    std::wstring file_name;
    std::wstring url;
    std::wstring sha256;
};

using ProgressFn = std::function<bool(unsigned long long done, unsigned long long total)>;

const std::vector<OsImage>& os_catalog();
bool http_get_text(const std::wstring& url, std::string& out, std::wstring& error);
bool http_download(const std::wstring& url, const fs::path& destination,
                   const ProgressFn& progress, std::wstring& error);
std::wstring sha256_of(const fs::path& file, const ProgressFn& progress);
bool resolve_image(const OsImage& image, ResolvedImage& out, std::wstring& error);
}
