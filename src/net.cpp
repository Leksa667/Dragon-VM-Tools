#include "net.hpp"
#include "strings.hpp"
#include <fstream>
#include <map>
#include <mutex>
#include <windows.h>

#include <bcrypt.h>
#include <winhttp.h>

namespace dvm {
namespace {

struct Handle {
  HINTERNET value = nullptr;
  ~Handle() {
    if (value)
      WinHttpCloseHandle(value);
  }
  operator HINTERNET() const { return value; }
};

std::wstring http_error(DWORD code) {
  return tr(S_ErrNetwork) + std::to_wstring(code);
}

bool open_request(const std::wstring &url, Handle &session, Handle &connection,
                  Handle &request, std::wstring &error) {
  URL_COMPONENTS parts{};
  parts.dwStructSize = sizeof(parts);
  wchar_t host[256]{};
  wchar_t path[4096]{};
  parts.lpszHostName = host;
  parts.dwHostNameLength = 255;
  parts.lpszUrlPath = path;
  parts.dwUrlPathLength = 4095;
  if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts)) {
    error = tr(S_ErrBadUrl);
    return false;
  }

  session.value = WinHttpOpen(L"DragonVMTools", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                              WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!session.value) {
    error = http_error(GetLastError());
    return false;
  }
  const DWORD timeout = 30000;
  WinHttpSetTimeouts(session.value, timeout, timeout, timeout, timeout);

  connection.value = WinHttpConnect(session.value, host, parts.nPort, 0);
  if (!connection.value) {
    error = http_error(GetLastError());
    return false;
  }

  const DWORD flags =
      parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0u;
  request.value = WinHttpOpenRequest(connection.value, L"GET", path, nullptr,
                                     WINHTTP_NO_REFERER,
                                     WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
  if (!request.value) {
    error = http_error(GetLastError());
    return false;
  }
  if (!WinHttpSendRequest(request.value, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                          WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
      !WinHttpReceiveResponse(request.value, nullptr)) {
    error = http_error(GetLastError());
    return false;
  }

  DWORD status = 0;
  DWORD size = sizeof(status);
  WinHttpQueryHeaders(request.value,
                      WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                      WINHTTP_HEADER_NAME_BY_INDEX, &status, &size,
                      WINHTTP_NO_HEADER_INDEX);
  if (status < 200 || status >= 300) {
    error = tr(S_ErrHttpStatus) + std::to_wstring(status);
    return false;
  }
  return true;
}

unsigned long long content_length(HINTERNET request) {
  wchar_t buffer[64]{};
  DWORD size = sizeof(buffer);
  if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_LENGTH,
                           WINHTTP_HEADER_NAME_BY_INDEX, buffer, &size,
                           WINHTTP_NO_HEADER_INDEX))
    return 0;
  try {
    return std::stoull(buffer);
  } catch (...) {
    return 0;
  }
}

} // namespace

const std::vector<OsImage> &os_catalog() {
  static const std::vector<OsImage> catalog = {
      {L"Windows 11 Enterprise Eval", L"Windows 11", L"", L"", L"", L"",
       L"https://go.microsoft.com/fwlink/p/?LinkID=2289029",
       L"Windows11_Enterprise_LTSC_Eval_x64.iso",
       L"https://www.microsoft.com/evalcenter/download-windows-11-enterprise", 5},
      {L"Windows Server 2022 Eval", L"Windows", L"", L"", L"", L"",
       L"https://go.microsoft.com/fwlink/p/?LinkID=2195280",
       L"WindowsServer2022_Eval_x64.iso",
       L"https://www.microsoft.com/evalcenter/download-windows-server-2022", 5},
      {L"Ubuntu 24.04 Desktop", L"Linux",
       L"https://releases.ubuntu.com/noble/",
       L"https://releases.ubuntu.com/noble/SHA256SUMS", L"ubuntu-",
       L"-desktop-amd64.iso", L"", L"", L"", 6},
      {L"Ubuntu 24.04 Server", L"Linux",
       L"https://releases.ubuntu.com/noble/",
       L"https://releases.ubuntu.com/noble/SHA256SUMS", L"ubuntu-",
       L"-live-server-amd64.iso", L"", L"", L"", 3},
      {L"Debian netinst", L"Linux",
       L"https://cdimage.debian.org/debian-cd/current/amd64/iso-cd/",
       L"https://cdimage.debian.org/debian-cd/current/amd64/iso-cd/SHA256SUMS",
       L"debian-", L"-amd64-netinst.iso", L"", L"", L"", 1},
      {L"Windows 11 (grand public)", L"Windows 11", L"", L"", L"", L"", L"", L"",
       L"https://www.microsoft.com/software-download/windows11", 6},
  };
  return catalog;
}

bool http_get_text(const std::wstring &url, std::string &out,
                   std::wstring &error) {
  for (int attempt = 0; attempt < 3; ++attempt) {
    if (attempt)
      Sleep(600);
    Handle session, connection, request;
    if (!open_request(url, session, connection, request, error))
      continue;
    out.clear();
    char buffer[16384];
    DWORD read = 0;
    bool failed = false;
    while (true) {
      if (!WinHttpReadData(request.value, buffer, sizeof(buffer), &read)) {
        failed = true;
        error = http_error(GetLastError());
        break;
      }
      if (!read)
        break;
      out.append(buffer, read);
      if (out.size() > 8u * 1024u * 1024u)
        break;
    }
    if (!failed && !out.empty())
      return true;
  }
  return false;
}

bool http_download(const std::wstring &url, const fs::path &destination,
                   const ProgressFn &progress, std::wstring &error) {
  Handle session, connection, request;
  if (!open_request(url, session, connection, request, error))
    return false;

  auto partial = destination;
  partial += L".part";
  std::error_code ec;
  fs::create_directories(destination.parent_path(), ec);
  std::ofstream file(partial, std::ios::binary | std::ios::trunc);
  if (!file) {
    error = tr(S_ErrWrite) + destination.filename().wstring();
    return false;
  }

  const unsigned long long total = content_length(request.value);
  unsigned long long done = 0;
  std::vector<char> buffer(262144);
  DWORD read = 0;
  while (WinHttpReadData(request.value, buffer.data(),
                         static_cast<DWORD>(buffer.size()), &read) &&
         read) {
    file.write(buffer.data(), read);
    if (!file) {
      error = tr(S_ErrWriteCut) + destination.filename().wstring();
      return false;
    }
    done += read;
    if (progress && !progress(done, total)) {
      file.close();
      fs::remove(partial, ec);
      error = tr(S_ToastCancelled);
      return false;
    }
  }
  file.close();

  if (total && done != total) {
    fs::remove(partial, ec);
    error = tr(S_ErrIncomplete);
    return false;
  }
  fs::remove(destination, ec);
  fs::rename(partial, destination, ec);
  if (ec) {
    error = tr(S_ErrWrite) + destination.filename().wstring();
    return false;
  }
  return true;
}

std::wstring sha256_of(const fs::path &file, const ProgressFn &progress) {
  BCRYPT_ALG_HANDLE algorithm = nullptr;
  if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr,
                                  0) != 0)
    return {};
  DWORD object_size = 0, copied = 0;
  BCryptGetProperty(algorithm, BCRYPT_OBJECT_LENGTH,
                    reinterpret_cast<PUCHAR>(&object_size), sizeof(object_size),
                    &copied, 0);
  std::vector<UCHAR> object(object_size);
  BCRYPT_HASH_HANDLE hash = nullptr;
  if (BCryptCreateHash(algorithm, &hash, object.data(), object_size, nullptr, 0,
                       0) != 0) {
    BCryptCloseAlgorithmProvider(algorithm, 0);
    return {};
  }

  std::wstring result;
  std::ifstream input(file, std::ios::binary);
  std::error_code ec;
  const unsigned long long total = fs::file_size(file, ec);
  unsigned long long done = 0;
  if (input) {
    std::vector<char> buffer(262144);
    bool cancelled = false;
    while (input.read(buffer.data(), static_cast<std::streamsize>(buffer.size())) ||
           input.gcount()) {
      const auto count = static_cast<ULONG>(input.gcount());
      if (!count)
        break;
      BCryptHashData(hash, reinterpret_cast<PUCHAR>(buffer.data()), count, 0);
      done += count;
      if (progress && !progress(done, total)) {
        cancelled = true;
        break;
      }
    }
    if (!cancelled) {
      UCHAR digest[32]{};
      if (BCryptFinishHash(hash, digest, sizeof(digest), 0) == 0) {
        wchar_t hex[3]{};
        for (UCHAR b : digest) {
          swprintf_s(hex, L"%02x", b);
          result += hex;
        }
      }
    }
  }
  BCryptDestroyHash(hash);
  BCryptCloseAlgorithmProvider(algorithm, 0);
  return result;
}

bool resolve_image(const OsImage &image, ResolvedImage &out,
                   std::wstring &error) {
  if (!image.direct_url.empty()) {
    out.url = image.direct_url;
    out.file_name = image.direct_name;
    out.sha256.clear();
    return true;
  }
  if (image.checksums.empty()) {
    error = tr(S_ErrNoDirectDownload);
    return false;
  }
  static std::mutex guard;
  static std::map<std::wstring, std::string> cache;
  std::string body;
  {
    std::lock_guard<std::mutex> lock(guard);
    if (const auto it = cache.find(image.checksums); it != cache.end())
      body = it->second;
  }
  if (body.empty()) {
    if (!http_get_text(image.checksums, body, error))
      return false;
    std::lock_guard<std::mutex> lock(guard);
    cache[image.checksums] = body;
  }

  for (const auto &line : split_lines(from_bytes(body))) {
    const auto space = line.find(L' ');
    if (space == std::wstring::npos)
      continue;
    std::wstring name = line.substr(space + 1);
    while (!name.empty() && (name.front() == L' ' || name.front() == L'*'))
      name.erase(name.begin());
    if (name.size() <= image.prefix.size() + image.suffix.size())
      continue;
    if (name.compare(0, image.prefix.size(), image.prefix) != 0)
      continue;
    if (!iswdigit(name[image.prefix.size()]))
      continue;
    if (name.compare(name.size() - image.suffix.size(), image.suffix.size(),
                     image.suffix) != 0)
      continue;
    out.file_name = name;
    out.sha256 = line.substr(0, space);
    out.url = image.base_url + name;
  }
  if (out.file_name.empty()) {
    error = tr(S_ErrNoImageFound);
    return false;
  }
  return true;
}

} // namespace dvm
