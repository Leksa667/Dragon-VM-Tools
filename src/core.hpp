#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace dvm {
namespace fs = std::filesystem;

enum class Provider { VMware, VirtualBox, LDPlayer, Unknown };
enum class SessionState { Creating, Running, Stopped, Kept, Failed };
enum class Language { French, English };
enum class LaunchMode { Clone, Snapshot };

struct Template {
    std::wstring id, name;
    Provider provider = Provider::Unknown;
    fs::path source;
    std::wstring os = L"Other";
    unsigned cpu = 2, ram_mb = 4096;
    bool offline = false;
    LaunchMode mode = LaunchMode::Clone;
    std::wstring snapshot;
};

struct Session {
    std::wstring id, template_id, provider_ref;
    Provider provider = Provider::Unknown;
    SessionState state = SessionState::Creating;
    fs::path root, exchange;
    unsigned long pid = 0;
    LaunchMode mode = LaunchMode::Clone;
};

struct Settings {
    Language language = Language::French;
};

struct AppPaths {
    fs::path root, config, sessions, downloads, log, settings;
    static AppPaths discover();
    void ensure() const;
};

std::wstring provider_name(Provider p);
Provider parse_provider(std::wstring_view value);
std::wstring state_name(SessionState s);
std::wstring make_id();
std::wstring timestamp();
std::wstring quote_arg(std::wstring_view value);
bool is_descendant(const fs::path& child, const fs::path& parent);
void append_log(const AppPaths& paths, std::wstring_view message);

std::string to_utf8(std::wstring_view value);
std::wstring from_bytes(std::string_view value);
std::optional<std::wstring> read_text(const fs::path& path);
bool write_text_atomic(const fs::path& path, std::wstring_view content, std::wstring& error);
std::vector<std::wstring> split_lines(const std::wstring& text);
std::wstring last_lines(const std::wstring& text, size_t count, size_t max_chars = 300);

class Store {
public:
    explicit Store(AppPaths paths);
    const AppPaths& paths() const { return paths_; }
    std::vector<Template> load_templates() const;
    bool save_templates(const std::vector<Template>& items, std::wstring& error) const;
    std::optional<Session> load_session() const;
    bool save_session(const Session& session, std::wstring& error) const;
    bool clear_session(const Session& session, std::wstring& error) const;
    Settings load_settings() const;
    bool save_settings(const Settings& settings, std::wstring& error) const;
private:
    AppPaths paths_;
};

inline constexpr unsigned long kTimeoutQuick = 60000;
inline constexpr unsigned long kTimeoutControl = 180000;
inline constexpr unsigned long kTimeoutCreate = 600000;
inline constexpr unsigned long kTimeoutInstall = 1800000;

struct ProcessResult {
    bool started = false;
    bool timed_out = false;
    unsigned long pid = 0;
    unsigned long exit_code = 0;
    std::wstring error;
    std::wstring output;
    bool ok() const { return started && !timed_out && exit_code == 0; }
};

ProcessResult run_process(const fs::path& exe, const std::wstring& args, bool wait,
                          bool hidden = false, unsigned long timeout_ms = kTimeoutQuick);
bool file_present(const fs::path& path);
std::optional<fs::path> find_executable(std::initializer_list<fs::path> paths);
std::optional<std::wstring> read_registry_string(void* root, const std::wstring& key,
                                                 const std::wstring& value);
}
