#include <windows.h>
#include <shellapi.h>

#include "core.hpp"
#include "net.hpp"
#include "providers.hpp"
#include "strings.hpp"
#include "ui.hpp"
#include "version.hpp"
#include <algorithm>
#include <cstdio>

using namespace dvm;

namespace {

HANDLE g_console = INVALID_HANDLE_VALUE;

void attach_console() {
  if (!AttachConsole(ATTACH_PARENT_PROCESS))
    AllocConsole();
  g_console = GetStdHandle(STD_OUTPUT_HANDLE);
  if (!g_console || g_console == INVALID_HANDLE_VALUE) {
    g_console = CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr,
                            OPEN_EXISTING, 0, nullptr);
    if (g_console != INVALID_HANDLE_VALUE) {
      SetStdHandle(STD_OUTPUT_HANDLE, g_console);
      SetStdHandle(STD_ERROR_HANDLE, g_console);
    }
  }
  SetConsoleOutputCP(CP_UTF8);
}

void say(const std::wstring &text) {
  if (g_console == INVALID_HANDLE_VALUE)
    return;
  DWORD written = 0;
  if (!WriteConsoleW(g_console, text.c_str(), static_cast<DWORD>(text.size()),
                     &written, nullptr)) {
    const std::string bytes = to_utf8(text);
    WriteFile(g_console, bytes.data(), static_cast<DWORD>(bytes.size()), &written,
              nullptr);
  }
}

void line(const std::wstring &text) { say(text + L"\n"); }

const Template *find_template(const std::vector<Template> &ts,
                              const std::wstring &key) {
  for (const auto &t : ts)
    if (t.id == key || t.name == key)
      return &t;
  return nullptr;
}

std::wstring option(int argc, wchar_t **argv, const wchar_t *name,
                    const std::wstring &fallback = L"") {
  for (int i = 2; i + 1 < argc; ++i)
    if (_wcsicmp(argv[i], name) == 0)
      return argv[i + 1];
  return fallback;
}

bool has_flag(int argc, wchar_t **argv, const wchar_t *name) {
  for (int i = 2; i < argc; ++i)
    if (_wcsicmp(argv[i], name) == 0)
      return true;
  return false;
}

unsigned number(const std::wstring &text, unsigned fallback) {
  try {
    const unsigned long value = std::stoul(text);
    return value ? static_cast<unsigned>(value) : fallback;
  } catch (...) {
    return fallback;
  }
}

Provider provider_of(const Session &s, const std::vector<Template> &templates) {
  if (s.provider != Provider::Unknown)
    return s.provider;
  if (const Template *t = find_template(templates, s.template_id))
    return t->provider;
  return Provider::Unknown;
}

void usage() {
  line(L"Dragon VM Tools " DVM_VERSION_STR);
  line(L"  list | status | doctor | version");
  line(L"  detect");
  line(L"  install <vmware|vbox|ldplayer>");
  line(L"  images | image <index>");
  line(L"  template import <chemin|index LDPlayer> [--provider ldplayer]");
  line(L"  create --name <nom> [--provider vbox|vmware|ldplayer] [--iso <fichier>]");
  line(L"         [--cpu N] [--ram Mo] [--disk Go] [--os windows11|windows10|linux]");
  line(L"         [--offline]");
  line(L"  launch <id|nom> [--file <chemin>] [--snapshot]");
  line(L"  stop | cleanup");
}

int cli(Store &store, int argc, wchar_t **argv) {
  attach_console();
  set_language(store.load_settings().language);
  auto templates = store.load_templates();
  const std::wstring cmd = argc > 1 ? argv[1] : L"";

  if (cmd == L"version" || cmd == L"--version") {
    line(L"Dragon VM Tools " DVM_VERSION_STR);
    return 0;
  }

  if (cmd == L"list") {
    for (const auto &t : templates)
      line(t.id + L"\t" + t.name + L"\t" + provider_name(t.provider) + L"\t" +
           (t.mode == LaunchMode::Snapshot ? L"snapshot" : L"clone"));
    return 0;
  }

  if (cmd == L"status") {
    auto s = store.load_session();
    if (!s) {
      line(tr(S_CliNoActiveSession));
      return 0;
    }
    line(s->id + L"\t" + state_name(s->state) + L"\t" +
         provider_name(provider_of(*s, templates)) + L"\t" + s->root.wstring());
    return 0;
  }

  if (cmd == L"doctor") {
    int missing = 0;
    for (auto p : {Provider::VMware, Provider::VirtualBox, Provider::LDPlayer}) {
      auto status = make_provider(p)->detect();
      line(provider_name(p) + L": " +
           (status.available ? L"OK - " + status.executable.wstring()
                             : L"absent"));
      if (!status.available)
        ++missing;
    }
    return missing ? 3 : 0;
  }

  if (cmd == L"install" && argc >= 3) {
    const std::wstring engine = argv[2];
    const Provider kind =
        _wcsicmp(engine.c_str(), L"vmware") == 0     ? Provider::VMware
        : _wcsicmp(engine.c_str(), L"ldplayer") == 0 ? Provider::LDPlayer
        : _wcsicmp(engine.c_str(), L"vbox") == 0 ||
                _wcsicmp(engine.c_str(), L"virtualbox") == 0
            ? Provider::VirtualBox
            : Provider::Unknown;
    auto provider = make_provider(kind);
    if (!provider) {
      line(tr(S_CliUnknownEngine));
      return 2;
    }
    if (provider->detect().available) {
      line(provider_name(kind) + tr(S_CliAlreadyInstalled));
      return 0;
    }
    std::wstring error;
    if (install_provider(kind, error)) {
      line(tr(S_CliInstalled) + provider_name(kind));
      return 0;
    }
    line(error);
    line(tr(S_CliOfficialSite) + provider->website());
    return 3;
  }

  if (cmd == L"images") {
    const auto &catalog = os_catalog();
    for (size_t i = 0; i < catalog.size(); ++i) {
      const auto &image = catalog[i];
      if (!image.downloadable()) {
        line(std::to_wstring(i) + L"\t" + image.name + L"\t" + image.page);
        continue;
      }
      ResolvedImage resolved;
      std::wstring error;
      if (resolve_image(image, resolved, error))
        line(std::to_wstring(i) + L"\t" + image.name + L"\t" +
             resolved.file_name + L"\t" +
             (resolved.sha256.empty() ? std::wstring(L"(sans empreinte officielle)")
                                      : resolved.sha256.substr(0, 16) + L"..."));
      else
        line(std::to_wstring(i) + L"\t" + image.name + L"\t" + error);
    }
    return 0;
  }

  if (cmd == L"image" && argc >= 3) {
    unsigned index = 999;
    try {
      index = static_cast<unsigned>(std::stoul(argv[2]));
    } catch (...) {
      index = 999;
    }
    const auto &catalog = os_catalog();
    if (index >= catalog.size()) {
      line(tr(S_ErrNoImageFound));
      return 2;
    }
    const auto &image = catalog[index];
    if (!image.downloadable()) {
      line(tr(S_ErrNoDirectDownload));
      line(tr(S_CliOfficialSite) + image.page);
      return 3;
    }
    ResolvedImage resolved;
    std::wstring error;
    if (!resolve_image(image, resolved, error)) {
      line(error);
      return 5;
    }
    const fs::path target = store.paths().downloads / resolved.file_name;
    std::error_code ec;
    if (!fs::exists(target, ec)) {
      auto report = [](unsigned long long done, unsigned long long total) {
        static unsigned last = 999;
        const unsigned percent =
            total ? static_cast<unsigned>(done * 100ull / total) : 0u;
        if (percent != last && percent % 5 == 0) {
          last = percent;
          say(L"\r" + std::to_wstring(percent) + L" %   ");
        }
        return true;
      };
      if (!http_download(resolved.url, target, report, error)) {
        line(L"");
        line(error);
        return 5;
      }
      line(L"");
    }
    const std::wstring digest = sha256_of(target, nullptr);
    if (!resolved.sha256.empty() && digest != resolved.sha256) {
      fs::remove(target, ec);
      line(tr(S_ErrChecksum));
      return 5;
    }
    line(tr(S_ToastImageReady) + target.wstring());
    line(L"sha256 " + digest);
    return 0;
  }

  if (cmd == L"detect") {
    unsigned added = 0;
    for (const auto &candidate : discover_all()) {
      const bool known =
          std::any_of(templates.begin(), templates.end(), [&](const Template &t) {
            return t.provider == candidate.provider &&
                   _wcsicmp(t.source.wstring().c_str(),
                            candidate.source.wstring().c_str()) == 0;
          });
      if (known)
        continue;
      Template t;
      t.id = make_id();
      t.name = candidate.name;
      t.provider = candidate.provider;
      t.source = candidate.source;
      t.os = candidate.os;
      templates.push_back(t);
      line(L"+ " + t.name + L"\t" + provider_name(t.provider));
      ++added;
    }
    if (!added) {
      line(tr(S_ToastNothingFound));
      return 0;
    }
    std::wstring error;
    if (!store.save_templates(templates, error)) {
      line(error);
      return 5;
    }
    return 0;
  }

  if (cmd == L"template" && argc >= 4 && std::wstring(argv[2]) == L"import") {
    const std::wstring forced = option(argc, argv, L"--provider");
    Template t;
    t.id = make_id();
    if (_wcsicmp(forced.c_str(), L"ldplayer") == 0) {
      t.provider = Provider::LDPlayer;
      t.source = argv[3];
      t.name = L"LDPlayer - " + std::wstring(argv[3]);
      t.os = L"Android";
    } else {
      const fs::path path = fs::absolute(argv[3]);
      if (_wcsicmp(path.extension().c_str(), L".vmx") == 0)
        t.provider = Provider::VMware;
      else if (_wcsicmp(path.extension().c_str(), L".vbox") == 0)
        t.provider = Provider::VirtualBox;
      std::error_code ec;
      if (t.provider == Provider::Unknown || !fs::exists(path, ec)) {
        line(tr(S_CliBadImport));
        return 2;
      }
      t.source = path;
      t.name = path.stem().wstring();
    }
    templates.push_back(t);
    std::wstring error;
    if (!store.save_templates(templates, error)) {
      line(error);
      return 5;
    }
    line(tr(S_CliTemplateImported) + t.id);
    return 0;
  }

  if (cmd == L"create") {
    CreateSpec spec;
    spec.name = option(argc, argv, L"--name");
    if (spec.name.empty()) {
      line(tr(S_CliNameRequired));
      return 2;
    }
    const std::wstring engine = option(argc, argv, L"--provider", L"vbox");
    spec.provider = _wcsicmp(engine.c_str(), L"vmware") == 0    ? Provider::VMware
                    : _wcsicmp(engine.c_str(), L"ldplayer") == 0 ? Provider::LDPlayer
                                                                : Provider::VirtualBox;
    const std::wstring iso = option(argc, argv, L"--iso");
    if (!iso.empty())
      spec.iso = fs::absolute(iso);
    spec.os = option(argc, argv, L"--os", L"Windows 11");
    spec.cpu = number(option(argc, argv, L"--cpu"), 2);
    spec.ram_mb = number(option(argc, argv, L"--ram"), 4096);
    spec.disk_gb = number(option(argc, argv, L"--disk"), 60);
    spec.offline = has_flag(argc, argv, L"--offline");
    spec.base_folder = store.paths().root / L"Machines";

    auto provider = make_provider(spec.provider);
    if (!provider || !provider->supports_create()) {
      line(tr(S_ErrNoCreate));
      return 3;
    }
    Template created;
    created.id = make_id();
    std::wstring error;
    if (!provider->create(spec, created, error)) {
      line(error);
      return 5;
    }
    templates.push_back(created);
    if (!store.save_templates(templates, error)) {
      line(error);
      return 5;
    }
    line(tr(S_CliMachineCreated) + created.id + L"\t" + created.source.wstring());
    return 0;
  }

  if (cmd == L"launch" && argc >= 3) {
    if (store.load_session()) {
      line(tr(S_CliSessionExists));
      return 4;
    }
    const Template *found = find_template(templates, argv[2]);
    if (!found) {
      line(tr(S_CliTemplateNotFound));
      return 2;
    }
    Template t = *found;
    if (has_flag(argc, argv, L"--snapshot"))
      t.mode = LaunchMode::Snapshot;
    auto provider = make_provider(t.provider);
    if (!provider) {
      line(tr(S_ToastUnknownProvider));
      return 3;
    }
    std::wstring error;
    if (!provider->validate(t, error)) {
      line(error);
      return 3;
    }
    Session s;
    s.id = make_id();
    s.template_id = t.id;
    s.provider = t.provider;
    s.mode = t.mode;
    s.state = SessionState::Creating;
    s.root = store.paths().sessions / s.id;
    s.exchange = s.root / L"Exchange";
    std::error_code ec;
    fs::create_directories(s.exchange, ec);
    for (int i = 3; i + 1 < argc; ++i)
      if (std::wstring(argv[i]) == L"--file") {
        const fs::path source = argv[++i];
        if (!fs::exists(source, ec)) {
          line(tr(S_CliFileNotFound));
          return 2;
        }
        if (fs::is_directory(source, ec))
          fs::copy(source, s.exchange / source.filename(),
                   fs::copy_options::recursive | fs::copy_options::overwrite_existing,
                   ec);
        else
          fs::copy_file(source, s.exchange / source.filename(),
                        fs::copy_options::overwrite_existing, ec);
        if (ec) {
          line(tr(S_CliCopyFailed));
          return 5;
        }
      }
    if (!provider->clone(t, s, error) || !provider->start(t, s, error)) {
      s.state = SessionState::Failed;
      std::wstring ignored;
      store.save_session(s, ignored);
      line(error);
      return 5;
    }
    s.state = SessionState::Running;
    if (!store.save_session(s, error)) {
      line(error);
      return 5;
    }
    line(tr(S_CliSessionStarted) + s.id);
    return 0;
  }

  if (cmd == L"stop" || cmd == L"cleanup") {
    auto s = store.load_session();
    if (!s) {
      if (cmd == L"cleanup")
        return 0;
      line(tr(S_CliNoSession));
      return 2;
    }
    const Provider kind = provider_of(*s, templates);
    auto provider = make_provider(kind);
    if (!provider) {
      line(tr(S_ToastUnknownProvider));
      return 3;
    }
    std::wstring error;
    if (cmd == L"stop") {
      if (!provider->stop(*s, error)) {
        line(error);
        return 5;
      }
      s->state = SessionState::Stopped;
      store.save_session(*s, error);
      return 0;
    }
    provider->stop(*s, error);
    if (!provider->destroy(*s, store.paths(), error) ||
        !store.clear_session(*s, error)) {
      line(error);
      return 5;
    }
    return 0;
  }

  usage();
  return 2;
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
  try {
    Store store(AppPaths::discover());
    int argc = 0;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    const int rc = argc > 1 ? cli(store, argc, argv) : run_gui(store);
    LocalFree(argv);
    return rc;
  } catch (const std::exception &e) {
    MessageBoxA(nullptr, e.what(), "Dragon VM Tools", MB_ICONERROR);
    return 5;
  }
}
