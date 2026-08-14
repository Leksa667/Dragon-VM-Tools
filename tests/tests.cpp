#include "core.hpp"
#include "net.hpp"
#include "providers.hpp"
#include "strings.hpp"
#include <fstream>
#include <iostream>
#include <set>

using namespace dvm;

int main() {
  int failures = 0;
  auto check = [&](bool value, const char *name) {
    if (!value) {
      std::cerr << "FAIL " << name << '\n';
      ++failures;
    }
  };

  check(parse_provider(L"VMware") == Provider::VMware, "provider VMware");
  check(parse_provider(L"garbage") == Provider::Unknown, "unknown provider");
  check(quote_arg(L"a b") == L"\"a b\"", "quoted space");
  check(quote_arg(L"a\\") == L"\"a\\\\\"", "quoted trailing slash");
  check(quote_arg(L"a\"b") == L"\"a\\\"b\"", "quoted inner quote");

  check(make_provider(Provider::Unknown) == nullptr, "unknown provider has no adapter");

  {
    Session stuck;
    stuck.id = L"stuck";
    stuck.provider = Provider::LDPlayer;
    stuck.state = SessionState::Failed;
    check(IVmProvider::nothing_created(stuck), "empty provider_ref detected");
    stuck.provider_ref = L"Dragon_x";
    check(!IVmProvider::nothing_created(stuck), "filled provider_ref detected");
  }
  check(make_provider(Provider::VMware) != nullptr, "vmware adapter exists");
  check(make_provider(Provider::LDPlayer)->kind() == Provider::LDPlayer,
        "ldplayer adapter kind");

  std::set<std::wstring> ids;
  for (int i = 0; i < 500; ++i)
    ids.insert(make_id());
  check(ids.size() == 500, "make_id has no collision");

  const std::wstring exotic = L"中文 Ελληνικά Ω émoji ✓ \u00e9\u4e2d";
  check(from_bytes(to_utf8(exotic)) == exotic, "utf8 round trip");

  check(last_lines(L"a\nb\nc\n", 2) == L"b / c", "last lines");
  check(split_lines(L"a\r\nb").size() == 2, "crlf split");

  auto base = fs::temp_directory_path() / (L"DragonVMToolsTests-" + make_id());
  AppPaths paths{base,
                 base / L"templates.tsv",
                 base / L"Sessions",
                 base / L"Downloads",
                 base / L"dragon.log",
                 base / L"settings.ini"};
  paths.ensure();
  Store store(paths);

  auto child = paths.sessions / L"abc";
  fs::create_directories(child);
  check(is_descendant(child, paths.sessions), "descendant accepted");
  check(!is_descendant(paths.sessions, child), "parent rejected");
  check(!is_descendant(paths.sessions, paths.sessions), "same path rejected");

  Template item;
  item.id = L"id";
  item.name = L"Test " + exotic;
  item.provider = Provider::LDPlayer;
  item.source = L"0";
  item.os = L"Android";
  item.cpu = 4;
  item.ram_mb = 4096;
  item.mode = LaunchMode::Snapshot;
  item.snapshot = L"Base " + exotic;

  std::wstring error;
  check(store.save_templates({item}, error), "save templates");
  auto items = store.load_templates();
  check(items.size() == 1, "load templates count");
  check(!items.empty() && items[0].name == item.name, "unicode name preserved");
  check(!items.empty() && items[0].snapshot == item.snapshot, "snapshot preserved");
  check(!items.empty() && items[0].mode == LaunchMode::Snapshot, "mode preserved");

  {
    std::ofstream damaged(paths.config, std::ios::binary | std::ios::app);
    damaged << "broken\tline\n";
  }
  check(store.load_templates().size() == 1, "corrupt row ignored");

  Settings settings;
  settings.language = Language::English;
  check(store.save_settings(settings, error), "save settings");
  check(store.load_settings().language == Language::English, "load settings");

  Session unsafe;
  unsafe.id = L"bad";
  unsafe.template_id = L"id";
  unsafe.state = SessionState::Running;
  unsafe.root = base / L"outside";
  check(!store.save_session(unsafe, error), "unsafe session rejected");

  Session failed;
  failed.id = L"f1";
  failed.template_id = L"id";
  failed.provider = Provider::LDPlayer;
  failed.state = SessionState::Failed;
  failed.root = paths.sessions / L"f1";
  failed.exchange = paths.sessions / L"f1" / L"Exchange";
  fs::create_directories(failed.exchange);
  check(store.save_session(failed, error), "save failed session");
  check(store.clear_session(failed, error), "failed session can be cleared");
  check(!fs::exists(failed.root), "failed session directory removed");

  Session session;
  session.id = L"s1";
  session.template_id = L"id";
  session.provider_ref = L"Dragon";
  session.provider = Provider::VirtualBox;
  session.state = SessionState::Running;
  session.root = paths.sessions / L"s1";
  session.exchange = paths.sessions / L"s1" / L"Exchange";
  session.pid = 42;
  fs::create_directories(session.exchange);
  check(store.save_session(session, error), "save session");

  auto loaded = store.load_session();
  check(loaded && loaded->id == L"s1", "load session");
  check(loaded && loaded->provider == Provider::VirtualBox, "session keeps provider");
  check(loaded && loaded->mode == LaunchMode::Clone, "session keeps mode");

  {
    std::wstring ignored;
    write_text_atomic(session.root / L".dragon-session", L"autre", ignored);
  }
  check(!store.clear_session(session, error), "mismatched manifest refused");
  check(fs::exists(session.root), "session kept after refusal");
  {
    std::wstring ignored;
    write_text_atomic(session.root / L".dragon-session", session.id, ignored);
  }
  bool cleaned = store.clear_session(session, error);
  if (!cleaned)
    std::wcerr << L"cleanup detail: " << error << L'\n';
  check(cleaned, "safe cleanup");
  check(!fs::exists(session.root), "session directory removed");

  const fs::path cmd = fs::path(L"C:\\Windows\\System32\\cmd.exe");
  if (fs::exists(cmd)) {
    auto echo = run_process(cmd, L"/c echo DragonProbe", true, true, 30000);
    check(echo.ok(), "process succeeds");
    check(echo.output.find(L"DragonProbe") != std::wstring::npos,
          "stdout captured");

    auto slow = run_process(cmd, L"/c ping -n 20 127.0.0.1 >nul", true, true, 1500);
    check(slow.timed_out, "slow process times out");
    check(slow.started, "slow process started");
  }

  set_language(Language::English);
  check(std::wstring(tr(S_NavMachines)) == L"Machines", "english table");
  set_language(Language::French);
  check(std::wstring(tr(S_Clean)) == L"Nettoyer", "french table");

  {
    const fs::path probe = base / L"sha.bin";
    std::ofstream out(probe, std::ios::binary);
    out << "abc";
    out.close();
    check(sha256_of(probe, nullptr) ==
              L"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
          "sha256 of abc");
    std::ofstream empty(base / L"empty.bin", std::ios::binary);
    empty.close();
    check(sha256_of(base / L"empty.bin", nullptr) ==
              L"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
          "sha256 of empty file");
    check(sha256_of(base / L"missing.bin", nullptr).empty(),
          "sha256 of missing file");
  }

  check(os_catalog().size() >= 3, "image catalog populated");
  for (const auto &image : os_catalog())
    check(!image.name.empty() &&
              (!image.checksums.empty() || !image.page.empty()),
          "image entry has a source");

  std::error_code ec;
  fs::remove_all(base, ec);
  return failures ? 1 : 0;
}
