#pragma once
#include "core.hpp"
#include "strings.hpp"
#include <memory>

namespace dvm {

struct ProviderStatus {
    bool available = false;
    fs::path executable;
    std::wstring detail;
};

struct VmCandidate {
    std::wstring name;
    fs::path source;
    Provider provider = Provider::Unknown;
    std::wstring os = L"Other";
};

struct CreateSpec {
    std::wstring name;
    Provider provider = Provider::VirtualBox;
    fs::path iso;
    fs::path base_folder;
    std::wstring os = L"Windows";
    unsigned cpu = 2;
    unsigned ram_mb = 4096;
    unsigned disk_gb = 60;
    bool offline = false;
};

class IVmProvider {
public:
    virtual ~IVmProvider() = default;
    virtual Provider kind() const = 0;
    virtual ProviderStatus detect() const = 0;
    virtual bool validate(const Template&, std::wstring&) const = 0;
    virtual bool clone(const Template&, Session&, std::wstring&) const = 0;
    virtual bool start(const Template&, Session&, std::wstring&) const = 0;
    virtual bool stop(const Session&, std::wstring&) const = 0;
    virtual bool transfer(const Session&, const fs::path&, std::wstring&) const { return true; }
    virtual bool destroy(const Session&, const AppPaths&, std::wstring&) const;
    static bool nothing_created(const Session& s) { return s.provider_ref.empty(); }
    virtual bool running(const Session&) const { return false; }
    virtual std::vector<VmCandidate> discover() const { return {}; }
    virtual bool supports_create() const { return false; }
    virtual bool create(const CreateSpec&, Template&, std::wstring& error) const;
    virtual std::wstring package_id() const { return {}; }
    virtual std::wstring website() const = 0;
};

std::unique_ptr<IVmProvider> make_provider(Provider p);
std::vector<ProviderStatus> detect_all();
std::vector<VmCandidate> discover_all();
std::optional<fs::path> winget_path();
bool install_provider(Provider p, std::wstring& error);
std::wstring describe_failure(const ProcessResult& result, std::wstring_view action);
inline std::wstring describe_failure(const ProcessResult& result, Str action) {
    return describe_failure(result, tr(action));
}
}
