#include "core.hpp"
#include <atomic>
#include <fstream>
#include <shlobj.h>
#include <sstream>
#include <thread>
#include <windows.h>

namespace dvm {
namespace {

std::vector<std::wstring> split(const std::wstring &s, wchar_t d) {
  std::vector<std::wstring> r;
  r.reserve(12);
  std::wstringstream x(s);
  std::wstring v;
  while (std::getline(x, v, d))
    r.push_back(v);
  return r;
}

std::wstring clean(std::wstring v) {
  for (auto &c : v)
    if (c == L'\t' || c == L'\r' || c == L'\n')
      c = L' ';
  return v;
}

std::wstring trim(std::wstring_view v) {
  size_t a = 0, b = v.size();
  while (a < b && (v[a] == L' ' || v[a] == L'\t' || v[a] == L'\r'))
    ++a;
  while (b > a && (v[b - 1] == L' ' || v[b - 1] == L'\t' || v[b - 1] == L'\r'))
    --b;
  return std::wstring(v.substr(a, b - a));
}

std::wstring decode(std::string_view bytes, unsigned page, bool strict) {
  if (bytes.empty())
    return {};
  const DWORD flags = strict && page == CP_UTF8 ? MB_ERR_INVALID_CHARS : 0;
  const int size = MultiByteToWideChar(page, flags, bytes.data(),
                                       static_cast<int>(bytes.size()), nullptr, 0);
  if (size <= 0)
    return {};
  std::wstring out(static_cast<size_t>(size), L'\0');
  MultiByteToWideChar(page, flags, bytes.data(), static_cast<int>(bytes.size()),
                      out.data(), size);
  return out;
}

fs::path exe_directory() {
  wchar_t buffer[MAX_PATH]{};
  const DWORD size = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
  if (!size || size >= MAX_PATH)
    return {};
  return fs::path(buffer).parent_path();
}

unsigned to_uint(const std::wstring &v, unsigned fallback) {
  try {
    const unsigned long parsed = std::stoul(v);
    return parsed > 4096u * 1024u ? fallback : static_cast<unsigned>(parsed);
  } catch (...) {
    return fallback;
  }
}

} // namespace

std::string to_utf8(std::wstring_view value) {
  if (value.empty())
    return {};
  const int size = WideCharToMultiByte(CP_UTF8, 0, value.data(),
                                       static_cast<int>(value.size()), nullptr, 0,
                                       nullptr, nullptr);
  if (size <= 0)
    return {};
  std::string out(static_cast<size_t>(size), '\0');
  WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
                      out.data(), size, nullptr, nullptr);
  return out;
}

std::wstring from_bytes(std::string_view value) {
  if (value.size() >= 3 && static_cast<unsigned char>(value[0]) == 0xEF &&
      static_cast<unsigned char>(value[1]) == 0xBB &&
      static_cast<unsigned char>(value[2]) == 0xBF)
    value.remove_prefix(3);
  if (auto utf8 = decode(value, CP_UTF8, true); !utf8.empty() || value.empty())
    return utf8;
  if (auto oem = decode(value, CP_OEMCP, false); !oem.empty())
    return oem;
  return decode(value, CP_ACP, false);
}

std::optional<std::wstring> read_text(const fs::path &path) {
  std::ifstream file(path, std::ios::binary);
  if (!file)
    return {};
  std::string bytes((std::istreambuf_iterator<char>(file)),
                    std::istreambuf_iterator<char>());
  return from_bytes(bytes);
}

bool write_text_atomic(const fs::path &path, std::wstring_view content,
                       std::wstring &error) {
  auto tmp = path;
  tmp += L".tmp";
  {
    std::ofstream file(tmp, std::ios::binary | std::ios::trunc);
    if (!file) {
      error = L"Écriture impossible : " + path.filename().wstring();
      return false;
    }
    const std::string bytes = to_utf8(content);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    file.flush();
    if (!file) {
      error = L"Écriture interrompue : " + path.filename().wstring();
      return false;
    }
  }
  if (!MoveFileExW(tmp.c_str(), path.c_str(),
                   MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    error = L"Remplacement atomique refusé (erreur " +
            std::to_wstring(GetLastError()) + L").";
    std::error_code ec;
    fs::remove(tmp, ec);
    return false;
  }
  return true;
}

std::vector<std::wstring> split_lines(const std::wstring &text) {
  std::vector<std::wstring> lines = split(text, L'\n');
  for (auto &line : lines)
    if (!line.empty() && line.back() == L'\r')
      line.pop_back();
  return lines;
}

std::wstring last_lines(const std::wstring &text, size_t count, size_t max_chars) {
  std::vector<std::wstring> kept;
  for (const auto &line : split_lines(text)) {
    auto value = trim(line);
    if (!value.empty())
      kept.push_back(std::move(value));
  }
  if (kept.empty())
    return {};
  std::wstring out;
  for (size_t i = kept.size() > count ? kept.size() - count : 0; i < kept.size(); ++i) {
    if (!out.empty())
      out += L" / ";
    out += kept[i];
  }
  if (out.size() > max_chars)
    out = out.substr(0, max_chars) + L"…";
  return out;
}

AppPaths AppPaths::discover() {
  fs::path root;
  const fs::path here = exe_directory();
  std::error_code ec;
  if (!here.empty() && fs::exists(here / L"portable.txt", ec)) {
    root = here / L"Data";
  } else {
    PWSTR p = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, nullptr,
                                    &p)))
      throw std::runtime_error("LocalAppData unavailable");
    root = fs::path(p) / L"DragonVMTools";
    CoTaskMemFree(p);
  }
  return {root,
          root / L"templates.tsv",
          root / L"Sessions",
          root / L"Downloads",
          root / L"dragon.log",
          root / L"settings.ini"};
}

void AppPaths::ensure() const {
  std::error_code ec;
  fs::create_directories(root, ec);
  fs::create_directories(sessions, ec);
  fs::create_directories(downloads, ec);
}

std::wstring provider_name(Provider p) {
  switch (p) {
  case Provider::VMware:
    return L"VMware";
  case Provider::VirtualBox:
    return L"VirtualBox";
  case Provider::LDPlayer:
    return L"LDPlayer";
  default:
    return L"Unknown";
  }
}

Provider parse_provider(std::wstring_view v) {
  if (v == L"VMware")
    return Provider::VMware;
  if (v == L"VirtualBox")
    return Provider::VirtualBox;
  if (v == L"LDPlayer")
    return Provider::LDPlayer;
  return Provider::Unknown;
}

std::wstring state_name(SessionState s) {
  switch (s) {
  case SessionState::Creating:
    return L"creating";
  case SessionState::Running:
    return L"running";
  case SessionState::Stopped:
    return L"stopped";
  case SessionState::Kept:
    return L"kept";
  default:
    return L"failed";
  }
}

std::wstring make_id() {
  static std::atomic<unsigned> sequence{0};
  SYSTEMTIME t{};
  GetSystemTime(&t);
  const unsigned tag =
      (sequence.fetch_add(1, std::memory_order_relaxed) +
       (GetCurrentProcessId() << 8)) &
      0xFFFFu;
  wchar_t b[64];
  swprintf_s(b, L"%04u%02u%02u-%02u%02u%02u-%03u%04X", t.wYear, t.wMonth, t.wDay,
             t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, tag);
  return b;
}

std::wstring timestamp() {
  SYSTEMTIME t{};
  GetLocalTime(&t);
  wchar_t b[32];
  swprintf_s(b, L"%04u-%02u-%02u %02u:%02u:%02u.%03u", t.wYear, t.wMonth, t.wDay,
             t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
  return b;
}

std::wstring quote_arg(std::wstring_view s) {
  std::wstring r = L"\"";
  unsigned sl = 0;
  for (wchar_t c : s) {
    if (c == L'\\') {
      ++sl;
      continue;
    }
    if (c == L'\"') {
      r.append(sl * 2 + 1, L'\\');
      r += c;
      sl = 0;
      continue;
    }
    r.append(sl, L'\\');
    sl = 0;
    r += c;
  }
  r.append(sl * 2, L'\\');
  return r + L"\"";
}

bool is_descendant(const fs::path &c, const fs::path &p) {
  std::error_code ec;
  auto cc = fs::weakly_canonical(c, ec);
  if (ec)
    return false;
  auto pp = fs::weakly_canonical(p, ec);
  if (ec)
    return false;
  auto a = cc.begin(), b = pp.begin();
  for (; b != pp.end(); ++a, ++b)
    if (a == cc.end() || _wcsicmp(a->c_str(), b->c_str()))
      return false;
  return cc != pp;
}

void append_log(const AppPaths &p, std::wstring_view m) {
  std::error_code ec;
  if (fs::exists(p.log, ec) && fs::file_size(p.log, ec) > 1024 * 1024) {
    auto old = p.log;
    old += L".1";
    fs::remove(old, ec);
    fs::rename(p.log, old, ec);
  }
  std::ofstream f(p.log, std::ios::binary | std::ios::app);
  if (!f)
    return;
  const std::string line = to_utf8(timestamp() + L"  " + std::wstring(m) + L"\r\n");
  f.write(line.data(), static_cast<std::streamsize>(line.size()));
}

Store::Store(AppPaths p) : paths_(std::move(p)) { paths_.ensure(); }

std::vector<Template> Store::load_templates() const {
  std::vector<Template> r;
  const auto text = read_text(paths_.config);
  if (!text)
    return r;
  for (const auto &line : split_lines(*text)) {
    if (line.empty())
      continue;
    auto x = split(line, L'\t');
    if (x.size() < 8 || x[0] == L"v1" || x[0] == L"v2")
      continue;
    Template t;
    t.id = x[0];
    t.name = x[1];
    t.provider = parse_provider(x[2]);
    t.source = x[3];
    t.os = x[4];
    t.cpu = to_uint(x[5], 2);
    t.ram_mb = to_uint(x[6], 4096);
    t.offline = x[7] == L"1";
    if (x.size() >= 9)
      t.mode = x[8] == L"snapshot" ? LaunchMode::Snapshot : LaunchMode::Clone;
    if (x.size() >= 10)
      t.snapshot = x[9];
    if (t.id.empty() || t.name.empty() || t.provider == Provider::Unknown) {
      append_log(paths_, L"Ligne de configuration ignorée car invalide.");
      continue;
    }
    if (t.cpu == 0)
      t.cpu = 1;
    if (t.ram_mb < 256)
      t.ram_mb = 256;
    r.push_back(std::move(t));
  }
  return r;
}

bool Store::save_templates(const std::vector<Template> &a, std::wstring &e) const {
  std::wstring text = L"v2\n";
  for (const auto &t : a)
    text += clean(t.id) + L'\t' + clean(t.name) + L'\t' +
            provider_name(t.provider) + L'\t' + clean(t.source.wstring()) + L'\t' +
            clean(t.os) + L'\t' + std::to_wstring(t.cpu) + L'\t' +
            std::to_wstring(t.ram_mb) + L'\t' + (t.offline ? L"1" : L"0") + L'\t' +
            (t.mode == LaunchMode::Snapshot ? L"snapshot" : L"clone") + L'\t' +
            clean(t.snapshot) + L'\n';
  return write_text_atomic(paths_.config, text, e);
}

std::optional<Session> Store::load_session() const {
  const auto text = read_text(paths_.root / L"active.session");
  if (!text)
    return {};
  auto x = split_lines(*text);
  while (!x.empty() && x.back().empty())
    x.pop_back();
  if (x.size() < 7)
    return {};
  Session s;
  s.id = x[0];
  s.template_id = x[1];
  s.provider_ref = x[2];
  const unsigned raw = to_uint(x[3], 4);
  s.state = static_cast<SessionState>(raw > 4 ? 4 : raw);
  s.root = x[4];
  s.exchange = x[5];
  s.pid = to_uint(x[6], 0);
  if (x.size() >= 8)
    s.provider = parse_provider(x[7]);
  if (x.size() >= 9)
    s.mode = x[8] == L"snapshot" ? LaunchMode::Snapshot : LaunchMode::Clone;
  if (s.id.empty() || !is_descendant(s.root, paths_.sessions) ||
      !is_descendant(s.exchange, s.root)) {
    append_log(paths_, L"Fichier de session invalide ignoré.");
    return {};
  }
  return s;
}

bool Store::save_session(const Session &s, std::wstring &e) const {
  if (!is_descendant(s.root, paths_.sessions)) {
    e = L"Chemin de session refusé.";
    return false;
  }
  std::error_code ec;
  fs::create_directories(s.root, ec);
  if (ec) {
    e = L"Répertoire de session impossible à créer.";
    return false;
  }
  std::wstring ignored;
  if (!write_text_atomic(s.root / L".dragon-session", s.id, ignored)) {
    e = L"Manifeste de session impossible à écrire.";
    return false;
  }
  const std::wstring text =
      s.id + L'\n' + s.template_id + L'\n' + s.provider_ref + L'\n' +
      std::to_wstring(static_cast<int>(s.state)) + L'\n' + s.root.wstring() + L'\n' +
      s.exchange.wstring() + L'\n' + std::to_wstring(s.pid) + L'\n' +
      provider_name(s.provider) + L'\n' +
      (s.mode == LaunchMode::Snapshot ? L"snapshot" : L"clone") + L'\n';
  return write_text_atomic(paths_.root / L"active.session", text, e);
}

bool Store::clear_session(const Session &s, std::wstring &e) const {
  std::wstring marker_id;
  if (const auto marker = read_text(s.root / L".dragon-session")) {
    const auto lines = split_lines(*marker);
    if (!lines.empty())
      marker_id = trim(lines[0]);
  }
  if (!is_descendant(s.root, paths_.sessions) || marker_id.empty() ||
      marker_id != s.id) {
    e = L"Refus de supprimer un chemin non géré ou un manifeste incohérent.";
    return false;
  }
  std::error_code ec;
  fs::remove_all(s.root, ec);
  if (ec) {
    const auto m = ec.message();
    e = L"Suppression du dossier de session refusée : " + from_bytes(m);
    return false;
  }
  fs::remove(paths_.root / L"active.session", ec);
  if (ec) {
    e = L"Clone supprimé, mais pointeur de session impossible à retirer.";
    return false;
  }
  return true;
}

Settings Store::load_settings() const {
  Settings s;
  const auto text = read_text(paths_.settings);
  if (!text)
    return s;
  for (const auto &line : split_lines(*text)) {
    const auto split_at = line.find(L'=');
    if (split_at == std::wstring::npos)
      continue;
    const auto key = trim(std::wstring_view(line).substr(0, split_at));
    const auto value = trim(std::wstring_view(line).substr(split_at + 1));
    if (key == L"language")
      s.language = value == L"en" ? Language::English : Language::French;
  }
  return s;
}

bool Store::save_settings(const Settings &s, std::wstring &e) const {
  const std::wstring text = std::wstring(L"language=") +
                            (s.language == Language::English ? L"en" : L"fr") +
                            L"\n";
  return write_text_atomic(paths_.settings, text, e);
}

ProcessResult run_process(const fs::path &exe, const std::wstring &args, bool wait,
                          bool hidden, unsigned long timeout_ms) {
  ProcessResult r;
  std::error_code ec;
  if (!fs::exists(exe, ec)) {
    r.error = L"Exécutable absent : " + exe.wstring();
    return r;
  }

  std::wstring cmd = quote_arg(exe.wstring()) + (args.empty() ? L"" : L" " + args);

  SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
  HANDLE read_end = nullptr, write_end = nullptr, nul = INVALID_HANDLE_VALUE;
  bool piped = false;
  if (wait && CreatePipe(&read_end, &write_end, &sa, 64 * 1024)) {
    SetHandleInformation(read_end, HANDLE_FLAG_INHERIT, 0);
    nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                      OPEN_EXISTING, 0, nullptr);
    piped = true;
  }

  STARTUPINFOW si{sizeof(si)};
  PROCESS_INFORMATION pi{};
  if (piped) {
    si.dwFlags |= STARTF_USESTDHANDLES;
    si.hStdOutput = write_end;
    si.hStdError = write_end;
    si.hStdInput = nul == INVALID_HANDLE_VALUE ? nullptr : nul;
  }
  if (hidden) {
    si.dwFlags |= STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
  }

  const BOOL created = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr,
                                      piped ? TRUE : FALSE,
                                      hidden ? CREATE_NO_WINDOW : 0, nullptr,
                                      exe.parent_path().c_str(), &si, &pi);
  if (write_end)
    CloseHandle(write_end);
  if (nul != INVALID_HANDLE_VALUE)
    CloseHandle(nul);
  if (!created) {
    if (read_end)
      CloseHandle(read_end);
    r.error = L"Lancement impossible (erreur " + std::to_wstring(GetLastError()) +
              L") : " + exe.filename().wstring();
    return r;
  }

  r.started = true;
  r.pid = pi.dwProcessId;

  std::string captured;
  std::thread drain;
  if (piped) {
    HANDLE source = read_end;
    drain = std::thread([source, &captured]() {
      char buffer[4096];
      DWORD got = 0;
      while (ReadFile(source, buffer, sizeof(buffer), &got, nullptr) && got) {
        if (captured.size() < 8192)
          captured.append(buffer, got);
      }
    });
  }

  if (wait) {
    const DWORD limit = timeout_ms ? timeout_ms : INFINITE;
    if (WaitForSingleObject(pi.hProcess, limit) == WAIT_TIMEOUT) {
      r.timed_out = true;
      TerminateProcess(pi.hProcess, 1);
      WaitForSingleObject(pi.hProcess, 5000);
    }
    GetExitCodeProcess(pi.hProcess, &r.exit_code);
  }

  if (drain.joinable()) {
    if (WaitForSingleObject(drain.native_handle(), 3000) == WAIT_TIMEOUT)
      CancelSynchronousIo(drain.native_handle());
    drain.join();
  }
  if (read_end)
    CloseHandle(read_end);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  r.output = from_bytes(captured);
  return r;
}

std::optional<fs::path> find_executable(std::initializer_list<fs::path> ps) {
  std::error_code ec;
  for (const auto &p : ps)
    if (!p.empty() && fs::exists(p, ec))
      return p;
  return {};
}

std::optional<std::wstring> read_registry_string(void *root, const std::wstring &key,
                                                 const std::wstring &value) {
  for (const REGSAM view : {KEY_WOW64_64KEY, KEY_WOW64_32KEY}) {
    HKEY handle = nullptr;
    if (RegOpenKeyExW(static_cast<HKEY>(root), key.c_str(), 0, KEY_READ | view,
                      &handle) != ERROR_SUCCESS)
      continue;
    wchar_t buffer[1024]{};
    DWORD size = sizeof(buffer) - sizeof(wchar_t);
    DWORD type = 0;
    const LSTATUS status =
        RegQueryValueExW(handle, value.empty() ? nullptr : value.c_str(), nullptr,
                         &type, reinterpret_cast<LPBYTE>(buffer), &size);
    RegCloseKey(handle);
    if (status == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ) &&
        buffer[0])
      return std::wstring(buffer);
  }
  return {};
}

} // namespace dvm
