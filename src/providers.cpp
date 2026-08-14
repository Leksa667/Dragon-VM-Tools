#include "providers.hpp"
#include <algorithm>
#include <cwctype>
#include <mutex>
#include <windows.h>

namespace dvm {
namespace {

constexpr wchar_t kBaseSnapshot[] = L"DragonBase";

std::wstring expand(const std::wstring &value) {
  if (value.find(L'%') == std::wstring::npos)
    return value;
  wchar_t buffer[1024]{};
  const DWORD size = ExpandEnvironmentStringsW(value.c_str(), buffer, 1024);
  return size && size <= 1024 ? std::wstring(buffer) : value;
}

std::wstring env(const wchar_t *name) {
  wchar_t buffer[1024]{};
  const DWORD size = GetEnvironmentVariableW(name, buffer, 1024);
  return size && size < 1024 ? std::wstring(buffer) : std::wstring();
}

fs::path join(const std::wstring &directory, const wchar_t *leaf) {
  if (directory.empty())
    return {};
  return fs::path(expand(directory)) / leaf;
}

fs::path registry_dir(const std::wstring &key, const std::wstring &value) {
  auto found = read_registry_string(HKEY_LOCAL_MACHINE, key, value);
  if (!found)
    return {};
  auto text = expand(*found);
  while (!text.empty() && (text.back() == L'\\' || text.back() == L'"'))
    text.pop_back();
  return text;
}

bool contains_ci(const std::wstring &haystack, const std::wstring &needle) {
  if (needle.empty() || needle.size() > haystack.size())
    return false;
  auto lower = [](std::wstring v) {
    for (auto &c : v)
      c = static_cast<wchar_t>(towlower(c));
    return v;
  };
  return lower(haystack).find(lower(needle)) != std::wstring::npos;
}

std::vector<std::wstring> split_fields(const std::wstring &row) {
  std::vector<std::wstring> fields;
  size_t start = 0;
  while (start <= row.size()) {
    const auto next = row.find(L',', start);
    if (next == std::wstring::npos) {
      fields.push_back(row.substr(start));
      break;
    }
    fields.push_back(row.substr(start, next - start));
    start = next + 1;
  }
  return fields;
}

std::wstring alnum_tail(const std::wstring &value, size_t count) {
  std::wstring compact;
  for (wchar_t c : value)
    if (iswalnum(c))
      compact += c;
  return compact.size() > count ? compact.substr(compact.size() - count) : compact;
}

std::wstring clone_name(const wchar_t *prefix, const std::wstring &session_id) {
  return prefix + alnum_tail(session_id, 10);
}

std::wstring exit_code_text(unsigned long code) {
  const long value = static_cast<long>(code);
  return value < 0 ? std::to_wstring(value) : std::to_wstring(code);
}

bool already_gone(const std::wstring &output) {
  for (const wchar_t *pattern :
       {L"could not find", L"does not exist", L"don't exist", L"not exist",
        L"no such", L"not powered on", L"not currently running",
        L"is not running"})
    if (contains_ci(output, pattern))
      return true;
  return false;
}

std::wstring unquote(std::wstring v) {
  if (v.size() >= 2 && v.front() == L'"' && v.back() == L'"')
    return v.substr(1, v.size() - 2);
  return v;
}

std::wstring machine_name_of(const fs::path &vbox_file) {
  const auto text = read_text(vbox_file);
  if (!text)
    return vbox_file.stem().wstring();
  const auto machine = text->find(L"<Machine");
  if (machine == std::wstring::npos)
    return vbox_file.stem().wstring();
  const auto attribute = text->find(L"name=\"", machine);
  if (attribute == std::wstring::npos)
    return vbox_file.stem().wstring();
  const auto begin = attribute + 6;
  const auto end = text->find(L'"', begin);
  if (end == std::wstring::npos || end == begin)
    return vbox_file.stem().wstring();
  return text->substr(begin, end - begin);
}

bool set_vmx_keys(
    const fs::path &vmx,
    const std::vector<std::pair<std::wstring, std::wstring>> &entries,
    std::wstring &error) {
  const auto text = read_text(vmx);
  if (!text) {
    error = tr(S_ErrVmxUnreadable) + vmx.filename().wstring();
    return false;
  }
  auto lines = split_lines(*text);
  for (const auto &[key, value] : entries) {
    const std::wstring assignment = key + L" = \"" + value + L"\"";
    bool replaced = false;
    for (auto &line : lines) {
      const auto separator = line.find(L'=');
      if (separator == std::wstring::npos)
        continue;
      std::wstring name = line.substr(0, separator);
      while (!name.empty() && (name.back() == L' ' || name.back() == L'\t'))
        name.pop_back();
      if (_wcsicmp(name.c_str(), key.c_str()) == 0) {
        line = assignment;
        replaced = true;
        break;
      }
    }
    if (!replaced)
      lines.push_back(assignment);
  }
  std::wstring out;
  for (const auto &line : lines)
    if (!line.empty())
      out += line + L'\n';
  return write_text_atomic(vmx, out, error);
}

const wchar_t *vbox_ostype(const std::wstring &os) {
  if (contains_ci(os, L"linux") || contains_ci(os, L"ubuntu"))
    return L"Ubuntu_64";
  if (contains_ci(os, L"windows 10") || contains_ci(os, L"win10"))
    return L"Windows10_64";
  if (contains_ci(os, L"windows"))
    return L"Windows11_64";
  return L"Other_64";
}

const wchar_t *vmware_ostype(const std::wstring &os) {
  if (contains_ci(os, L"linux") || contains_ci(os, L"ubuntu"))
    return L"ubuntu-64";
  if (contains_ci(os, L"windows 10") || contains_ci(os, L"win10"))
    return L"windows9-64";
  if (contains_ci(os, L"windows"))
    return L"windows11-64";
  return L"other-64";
}

class CachedProvider : public IVmProvider {
public:
  ProviderStatus detect() const final {
    std::lock_guard<std::mutex> lock(guard_);
    if (!cached_)
      cached_ = probe();
    return *cached_;
  }

protected:
  virtual ProviderStatus probe() const = 0;
  fs::path tool() const { return detect().executable; }

private:
  mutable std::mutex guard_;
  mutable std::optional<ProviderStatus> cached_;
};

class VMwareProvider final : public CachedProvider {
public:
  std::wstring website() const override {
    return L"https://www.vmware.com/products/desktop-hypervisor/workstation-and-fusion";
  }

  Provider kind() const override { return Provider::VMware; }

  ProviderStatus probe() const override {
    auto found = find_executable(
        {join(registry_dir(L"SOFTWARE\\VMware, Inc.\\VMware Workstation",
                           L"InstallPath")
                  .wstring(),
              L"vmrun.exe"),
         join(env(L"ProgramFiles(x86)"), L"VMware\\VMware Workstation\\vmrun.exe"),
         join(env(L"ProgramFiles"), L"VMware\\VMware Workstation\\vmrun.exe"),
         L"C:\\Program Files (x86)\\VMware\\VMware Workstation\\vmrun.exe",
         L"C:\\Program Files\\VMware\\VMware Workstation\\vmrun.exe"});
    return {found.has_value(), found.value_or(L""),
            found ? L"vmrun detected" : L"VMware Workstation not installed"};
  }

  bool validate(const Template &t, std::wstring &e) const override {
    if (!detect().available) {
      e = tr(S_ErrVmwareMissing);
      return false;
    }
    std::error_code ec;
    if (!fs::exists(t.source, ec) ||
        _wcsicmp(t.source.extension().c_str(), L".vmx")) {
      e = tr(S_ErrVmxInvalid) + t.source.wstring();
      return false;
    }
    return true;
  }

  bool clone(const Template &t, Session &s, std::wstring &e) const override {
    if (t.mode == LaunchMode::Snapshot) {
      const std::wstring name = snapshot_name(t);
      if (!ensure_snapshot(t.source, name, e))
        return false;
      auto revert = run_process(tool(),
                                L"-T ws revertToSnapshot " +
                                    quote_arg(t.source.wstring()) + L" " +
                                    quote_arg(name),
                                true, true, kTimeoutControl);
      if (!revert.ok()) {
        e = describe_failure(revert, S_ErrRevertVmware);
        return false;
      }
      s.provider_ref = t.source.wstring();
      apply_hardware(t, t.source);
      share_exchange(s);
      return true;
    }

    std::error_code ec;
    fs::create_directories(s.root, ec);
    if (!ensure_snapshot(t.source, kBaseSnapshot, e))
      return false;
    const auto target = s.root / (t.source.stem().wstring() + L".vmx");
    auto result = run_process(tool(),
                              L"-T ws clone " + quote_arg(t.source.wstring()) +
                                  L" " + quote_arg(target.wstring()) +
                                  L" linked -snapshot=" + quote_arg(kBaseSnapshot) +
                                  L" -cloneName=" + quote_arg(clone_name(L"Dragon-", s.id)),
                              true, true, kTimeoutCreate);
    if (!result.ok()) {
      e = describe_failure(result, S_ErrCloneVmware);
      return false;
    }
    s.provider_ref = target.wstring();
    apply_hardware(t, target);
    share_exchange(s);
    return true;
  }

  bool start(const Template &, Session &s, std::wstring &e) const override {
    auto result = run_process(tool(),
                              L"-T ws start " + quote_arg(s.provider_ref) + L" gui",
                              true, true, kTimeoutControl);
    if (!result.ok()) {
      e = describe_failure(result, S_ErrStartVmware);
      return false;
    }
    return true;
  }

  bool stop(const Session &s, std::wstring &e) const override {
    if (nothing_created(s))
      return true;
    auto result = run_process(tool(),
                              L"-T ws stop " + quote_arg(s.provider_ref) + L" soft",
                              true, true, kTimeoutControl);
    if (!result.ok() && !already_gone(result.output)) {
      auto hard = run_process(tool(),
                              L"-T ws stop " + quote_arg(s.provider_ref) + L" hard",
                              true, true, kTimeoutControl);
      if (!hard.ok()) {
        e = describe_failure(result, S_ErrStopVmware);
        return false;
      }
    }
    return true;
  }

  bool destroy(const Session &s, const AppPaths &p,
               std::wstring &e) const override {
    if (!IVmProvider::destroy(s, p, e))
      return false;
    if (nothing_created(s))
      return true;
    if (s.mode == LaunchMode::Snapshot)
      return true;
    auto result =
        run_process(tool(), L"-T ws deleteVM " + quote_arg(s.provider_ref), true,
                    true, kTimeoutControl);
    if (!result.ok() && !already_gone(result.output))
      append_log(p, L"VMware deleteVM refused: " + last_lines(result.output, 2));
    return true;
  }

  bool running(const Session &s) const override {
    auto result = run_process(tool(), L"-T ws list", true, true, kTimeoutQuick);
    return result.ok() && contains_ci(result.output, s.provider_ref);
  }

  std::vector<VmCandidate> discover() const override {
    std::vector<VmCandidate> found;
    if (!detect().available)
      return found;
    const auto inventory = fs::path(env(L"APPDATA")) / L"VMware" / L"inventory.vmls";
    const auto text = read_text(inventory);
    if (!text)
      return found;
    std::error_code ec;
    for (const auto &line : split_lines(*text)) {
      if (line.find(L".config") == std::wstring::npos)
        continue;
      const auto separator = line.find(L'=');
      if (separator == std::wstring::npos)
        continue;
      std::wstring raw = line.substr(separator + 1);
      while (!raw.empty() && (raw.front() == L' ' || raw.front() == L'\t'))
        raw.erase(raw.begin());
      while (!raw.empty() && (raw.back() == L' ' || raw.back() == L'\t'))
        raw.pop_back();
      const fs::path config = unquote(raw);
      if (config.empty() || !fs::exists(config, ec))
        continue;
      if (_wcsicmp(config.extension().c_str(), L".vmx"))
        continue;
      found.push_back({config.stem().wstring(), config, Provider::VMware,
                       L"Other"});
    }
    return found;
  }

  bool supports_create() const override { return true; }

  bool create(const CreateSpec &spec, Template &out,
              std::wstring &e) const override {
    if (!detect().available) {
      e = tr(S_ErrVmwareMissing);
      return false;
    }
    const auto vdisk = tool().parent_path() / L"vmware-vdiskmanager.exe";
    std::error_code ec;
    if (!fs::exists(vdisk, ec)) {
      e = tr(S_ErrVdiskMissing);
      return false;
    }
    const auto folder = spec.base_folder / spec.name;
    fs::create_directories(folder, ec);
    if (ec) {
      e = tr(S_ErrFolderCreate);
      return false;
    }
    const auto disk = folder / (spec.name + L".vmdk");
    auto made = run_process(vdisk,
                            L"-c -s " + std::to_wstring(spec.disk_gb) +
                                L"GB -a lsilogic -t 1 " +
                                quote_arg(disk.wstring()),
                            true, true, kTimeoutCreate);
    if (!made.ok()) {
      e = describe_failure(made, S_ErrDiskCreate);
      return false;
    }
    const auto vmx = folder / (spec.name + L".vmx");
    std::wstring content =
        std::wstring(L".encoding = \"UTF-8\"\n") + L"config.version = \"8\"\n" +
        L"virtualHW.version = \"19\"\n" + L"displayName = \"" + spec.name + L"\"\n" +
        L"guestOS = \"" + vmware_ostype(spec.os) + L"\"\n" + L"numvcpus = \"" +
        std::to_wstring(spec.cpu) + L"\"\n" + L"cpuid.coresPerSocket = \"1\"\n" +
        L"memsize = \"" + std::to_wstring(spec.ram_mb) + L"\"\n" +
        L"firmware = \"efi\"\n" + L"scsi0.present = \"TRUE\"\n" +
        L"scsi0.virtualDev = \"lsisas1068\"\n" + L"scsi0:0.present = \"TRUE\"\n" +
        L"scsi0:0.fileName = \"" + disk.filename().wstring() + L"\"\n" +
        L"sata0.present = \"TRUE\"\n" + L"sata0:0.present = \"TRUE\"\n" +
        L"sata0:0.deviceType = \"cdrom-image\"\n" + L"sata0:0.fileName = \"" +
        spec.iso.wstring() + L"\"\n" + L"sata0:0.startConnected = \"TRUE\"\n" +
        L"ethernet0.present = \"" + (spec.offline ? L"FALSE" : L"TRUE") + L"\"\n" +
        L"ethernet0.connectionType = \"nat\"\n" +
        L"ethernet0.virtualDev = \"e1000e\"\n" + L"usb.present = \"TRUE\"\n" +
        L"ehci.present = \"TRUE\"\n" + L"sound.present = \"FALSE\"\n" +
        L"tools.syncTime = \"FALSE\"\n" + L"vmci0.present = \"TRUE\"\n" +
        L"mks.enable3d = \"TRUE\"\n" + L"svga.autodetect = \"TRUE\"\n";
    if (spec.iso.empty())
      content = content.substr(0, content.find(L"sata0.present"));
    if (!write_text_atomic(vmx, content, e))
      return false;
    out.provider = Provider::VMware;
    out.source = vmx;
    out.name = spec.name;
    out.os = spec.os;
    out.cpu = spec.cpu;
    out.ram_mb = spec.ram_mb;
    out.offline = spec.offline;
    return true;
  }

private:
  static std::wstring snapshot_name(const Template &t) {
    return t.snapshot.empty() ? std::wstring(kBaseSnapshot) : t.snapshot;
  }

  bool ensure_snapshot(const fs::path &vmx, const std::wstring &name,
                       std::wstring &e) const {
    auto list = run_process(tool(),
                            L"-T ws listSnapshots " + quote_arg(vmx.wstring()),
                            true, true, kTimeoutQuick);
    if (list.ok() && contains_ci(list.output, name))
      return true;
    auto taken = run_process(tool(),
                             L"-T ws snapshot " + quote_arg(vmx.wstring()) + L" " +
                                 quote_arg(name),
                             true, true, kTimeoutCreate);
    if (!taken.ok()) {
      e = describe_failure(taken,
                           S_ErrNoSnapshotVmware);
      return false;
    }
    return true;
  }

  void apply_hardware(const Template &t, const fs::path &vmx) const {
    std::wstring ignored;
    std::vector<std::pair<std::wstring, std::wstring>> entries{
        {L"numvcpus", std::to_wstring(t.cpu)},
        {L"memsize", std::to_wstring(t.ram_mb)},
        {L"ethernet0.present", t.offline ? L"FALSE" : L"TRUE"}};
    if (!t.offline)
      entries.push_back({L"ethernet0.connectionType", L"nat"});
    set_vmx_keys(vmx, entries, ignored);
  }

  void share_exchange(const Session &s) const {
    run_process(tool(), L"-T ws enableSharedFolders " + quote_arg(s.provider_ref),
                true, true, kTimeoutQuick);
    run_process(tool(),
                L"-T ws addSharedFolder " + quote_arg(s.provider_ref) +
                    L" DragonDrop " + quote_arg(s.exchange.wstring()),
                true, true, kTimeoutQuick);
  }
};

class VBoxProvider final : public CachedProvider {
public:
  std::wstring package_id() const override { return L"Oracle.VirtualBox"; }

  std::wstring website() const override {
    return L"https://www.virtualbox.org/wiki/Downloads";
  }

  Provider kind() const override { return Provider::VirtualBox; }

  ProviderStatus probe() const override {
    auto found = find_executable(
        {join(registry_dir(L"SOFTWARE\\Oracle\\VirtualBox", L"InstallDir").wstring(),
              L"VBoxManage.exe"),
         join(env(L"VBOX_MSI_INSTALL_PATH"), L"VBoxManage.exe"),
         join(env(L"VBOX_INSTALL_PATH"), L"VBoxManage.exe"),
         join(env(L"ProgramFiles"), L"Oracle\\VirtualBox\\VBoxManage.exe"),
         L"C:\\Program Files\\Oracle\\VirtualBox\\VBoxManage.exe"});
    return {found.has_value(), found.value_or(L""),
            found ? L"VBoxManage detected" : L"VirtualBox not installed"};
  }

  bool validate(const Template &t, std::wstring &e) const override {
    if (!detect().available) {
      e = tr(S_ErrVboxMissing);
      return false;
    }
    std::error_code ec;
    if (!fs::exists(t.source, ec) ||
        _wcsicmp(t.source.extension().c_str(), L".vbox")) {
      e = tr(S_ErrVboxInvalid) + t.source.wstring();
      return false;
    }
    return true;
  }

  bool clone(const Template &t, Session &s, std::wstring &e) const override {
    const std::wstring master = machine_name_of(t.source);
    if (t.mode == LaunchMode::Snapshot) {
      const std::wstring snapshot =
          t.snapshot.empty() ? std::wstring(kBaseSnapshot) : t.snapshot;
      if (!ensure_snapshot(master, snapshot, e))
        return false;
      auto restore = run_process(tool(),
                                 L"snapshot " + quote_arg(master) + L" restore " +
                                     quote_arg(snapshot),
                                 true, true, kTimeoutControl);
      if (!restore.ok()) {
        e = describe_failure(restore, S_ErrRevertVbox);
        return false;
      }
      s.provider_ref = master;
      apply_hardware(t, master);
      share_exchange(s, master);
      return true;
    }

    std::error_code ec;
    fs::create_directories(s.root, ec);
    if (!ensure_snapshot(master, kBaseSnapshot, e))
      return false;
    const std::wstring name = clone_name(L"Dragon-", s.id);
    auto result = run_process(tool(),
                              L"clonevm " + quote_arg(master) + L" --name " +
                                  quote_arg(name) + L" --basefolder " +
                                  quote_arg(s.root.wstring()) +
                                  L" --options link --snapshot " +
                                  quote_arg(kBaseSnapshot) + L" --register",
                              true, true, kTimeoutCreate);
    if (!result.ok()) {
      e = describe_failure(result, S_ErrCloneVbox);
      return false;
    }
    s.provider_ref = name;
    apply_hardware(t, name);
    if (!share_exchange(s, name)) {
      e = tr(S_ErrShareFailed);
      return false;
    }
    return true;
  }

  bool start(const Template &, Session &s, std::wstring &e) const override {
    auto result = run_process(tool(),
                              L"startvm " + quote_arg(s.provider_ref) +
                                  L" --type gui",
                              true, true, kTimeoutControl);
    if (!result.ok()) {
      e = describe_failure(result, S_ErrStartVbox);
      return false;
    }
    return true;
  }

  bool stop(const Session &s, std::wstring &e) const override {
    const std::wstring name = reference(s);
    auto result = run_process(tool(),
                              L"controlvm " + quote_arg(name) + L" acpipowerbutton",
                              true, true, kTimeoutControl);
    if (!result.ok() && !already_gone(result.output)) {
      auto hard = run_process(tool(),
                              L"controlvm " + quote_arg(name) + L" poweroff", true,
                              true, kTimeoutControl);
      if (!hard.ok() && !already_gone(hard.output)) {
        e = describe_failure(result, S_ErrStopVbox);
        return false;
      }
    }
    return true;
  }

  bool destroy(const Session &s, const AppPaths &p,
               std::wstring &e) const override {
    if (!IVmProvider::destroy(s, p, e))
      return false;
    const std::wstring name = reference(s);
    if (s.mode == LaunchMode::Snapshot) {
      run_process(tool(),
                  L"sharedfolder remove " + quote_arg(name) + L" --name DragonDrop",
                  true, true, kTimeoutQuick);
      return true;
    }
    auto result = run_process(tool(),
                              L"unregistervm " + quote_arg(name) + L" --delete", true,
                              true, kTimeoutCreate);
    if (!result.ok() && !already_gone(result.output)) {
      e = describe_failure(result, S_ErrDeleteVbox);
      return false;
    }
    return true;
  }

  std::wstring reference(const Session &s) const {
    return s.provider_ref.empty() ? clone_name(L"Dragon-", s.id) : s.provider_ref;
  }

  bool running(const Session &s) const override {
    auto result = run_process(tool(), L"list runningvms", true, true, kTimeoutQuick);
    return result.ok() && contains_ci(result.output, s.provider_ref);
  }

  std::vector<VmCandidate> discover() const override {
    std::vector<VmCandidate> found;
    if (!detect().available)
      return found;
    auto list = run_process(tool(), L"list vms", true, true, kTimeoutQuick);
    if (!list.ok())
      return found;
    for (const auto &line : split_lines(list.output)) {
      const auto open = line.find(L'"');
      const auto close = line.rfind(L'"');
      if (open == std::wstring::npos || close <= open)
        continue;
      const std::wstring name = line.substr(open + 1, close - open - 1);
      if (name.empty() || name.rfind(L"Dragon-", 0) == 0)
        continue;
      auto info = run_process(tool(),
                              L"showvminfo " + quote_arg(name) + L" --machinereadable",
                              true, true, kTimeoutQuick);
      fs::path config;
      std::wstring os = L"Other";
      for (const auto &row : split_lines(info.output)) {
        if (row.rfind(L"CfgFile=", 0) == 0)
          config = unquote(row.substr(8));
        else if (row.rfind(L"ostype=", 0) == 0)
          os = unquote(row.substr(7));
      }
      if (config.empty())
        continue;
      found.push_back({name, config, Provider::VirtualBox, os});
    }
    return found;
  }

  bool supports_create() const override { return true; }

  bool create(const CreateSpec &spec, Template &out,
              std::wstring &e) const override {
    if (!detect().available) {
      e = tr(S_ErrVboxMissing);
      return false;
    }
    const auto exe = tool();
    std::error_code ec;
    fs::create_directories(spec.base_folder, ec);
    auto made = run_process(exe,
                            L"createvm --name " + quote_arg(spec.name) +
                                L" --ostype " + vbox_ostype(spec.os) +
                                L" --basefolder " +
                                quote_arg(spec.base_folder.wstring()) +
                                L" --register",
                            true, true, kTimeoutControl);
    if (!made.ok()) {
      e = describe_failure(made, S_ErrCreateVbox);
      return false;
    }
    run_process(exe,
                L"modifyvm " + quote_arg(spec.name) + L" --cpus " +
                    std::to_wstring(spec.cpu) + L" --memory " +
                    std::to_wstring(spec.ram_mb) +
                    L" --vram 128 --graphicscontroller vmsvga --firmware efi --boot1 dvd --boot2 disk --usbohci on --clipboard-mode bidirectional --nic1 " + (spec.offline ? L"none" : L"nat"),
                true, true, kTimeoutControl);

    const auto disk = spec.base_folder / spec.name / (spec.name + L".vdi");
    auto medium = run_process(exe,
                              L"createmedium disk --filename " +
                                  quote_arg(disk.wstring()) + L" --size " +
                                  std::to_wstring(spec.disk_gb * 1024) +
                                  L" --format VDI",
                              true, true, kTimeoutCreate);
    if (!medium.ok()) {
      e = describe_failure(medium, S_ErrDiskCreate);
      return false;
    }
    run_process(exe,
                L"storagectl " + quote_arg(spec.name) +
                    L" --name SATA --add sata --controller IntelAhci --portcount 2",
                true, true, kTimeoutControl);
    auto attached = run_process(exe,
                                L"storageattach " + quote_arg(spec.name) +
                                    L" --storagectl SATA --port 0 --device 0 --type hdd --medium " +
                                    quote_arg(disk.wstring()),
                                true, true, kTimeoutControl);
    if (!attached.ok()) {
      e = describe_failure(attached, S_ErrDiskAttach);
      return false;
    }
    if (!spec.iso.empty()) {
      run_process(exe,
                  L"storageattach " + quote_arg(spec.name) +
                      L" --storagectl SATA --port 1 --device 0 --type dvddrive --medium " + quote_arg(spec.iso.wstring()),
                  true, true, kTimeoutControl);
    }
    out.provider = Provider::VirtualBox;
    out.source = spec.base_folder / spec.name / (spec.name + L".vbox");
    out.name = spec.name;
    out.os = spec.os;
    out.cpu = spec.cpu;
    out.ram_mb = spec.ram_mb;
    out.offline = spec.offline;
    return true;
  }

private:
  bool ensure_snapshot(const std::wstring &machine, const std::wstring &name,
                       std::wstring &e) const {
    auto list = run_process(tool(), L"snapshot " + quote_arg(machine) + L" list",
                            true, true, kTimeoutQuick);
    if (list.ok() && contains_ci(list.output, name))
      return true;
    auto taken = run_process(tool(),
                             L"snapshot " + quote_arg(machine) + L" take " +
                                 quote_arg(name) + L" --description " +
                                 quote_arg(L"Dragon VM Tools base point"),
                             true, true, kTimeoutCreate);
    if (!taken.ok()) {
      e = describe_failure(taken,
                           S_ErrNoSnapshotVbox);
      return false;
    }
    return true;
  }

  void apply_hardware(const Template &t, const std::wstring &machine) const {
    run_process(tool(),
                L"modifyvm " + quote_arg(machine) + L" --cpus " +
                    std::to_wstring(t.cpu) + L" --memory " +
                    std::to_wstring(t.ram_mb) + L" --nic1 " +
                    (t.offline ? L"none" : L"nat"),
                true, true, kTimeoutControl);
  }

  bool share_exchange(const Session &s, const std::wstring &machine) const {
    run_process(tool(),
                L"sharedfolder remove " + quote_arg(machine) + L" --name DragonDrop",
                true, true, kTimeoutQuick);
    auto result = run_process(tool(),
                              L"sharedfolder add " + quote_arg(machine) +
                                  L" --name DragonDrop --hostpath " +
                                  quote_arg(s.exchange.wstring()) +
                                  L" --automount --auto-mount-point /media/DragonDrop",
                              true, true, kTimeoutQuick);
    if (result.ok())
      return true;
    return run_process(tool(),
                       L"sharedfolder add " + quote_arg(machine) +
                           L" --name DragonDrop --hostpath " +
                           quote_arg(s.exchange.wstring()) + L" --automount",
                       true, true, kTimeoutQuick)
        .ok();
  }
};

class LDProvider final : public CachedProvider {
public:
  std::wstring website() const override { return L"https://www.ldplayer.net/"; }

  Provider kind() const override { return Provider::LDPlayer; }

  ProviderStatus probe() const override {
    std::vector<fs::path> candidates;
    for (const wchar_t *key : {L"SOFTWARE\\leidian\\LDPlayer9",
                               L"SOFTWARE\\XuanZhi9\\LDPlayer9",
                               L"SOFTWARE\\leidian\\LDPlayer"}) {
      const auto dir = registry_dir(key, L"InstallDir");
      if (!dir.empty()) {
        candidates.push_back(dir / L"ldconsole.exe");
        candidates.push_back(dir / L"dnconsole.exe");
      }
    }
    for (const wchar_t *root : {L"C:\\LDPlayer\\LDPlayer9", L"D:\\LDPlayer\\LDPlayer9",
                                L"C:\\LDPlayer\\LDPlayer64", L"C:\\ChangZhi\\LDPlayer9"}) {
      candidates.push_back(fs::path(root) / L"ldconsole.exe");
      candidates.push_back(fs::path(root) / L"dnconsole.exe");
    }
    std::error_code ec;
    for (const auto &candidate : candidates)
      if (fs::exists(candidate, ec))
        return {true, candidate, L"LDPlayer detected"};
    return {false, L"", L"LDPlayer not installed"};
  }

  bool validate(const Template &t, std::wstring &e) const override {
    if (!detect().available) {
      e = tr(S_ErrLdMissing);
      return false;
    }
    if (t.source.empty()) {
      e = tr(S_ErrLdInstance);
      return false;
    }
    return true;
  }

  bool clone(const Template &t, Session &s, std::wstring &e) const override {
    std::error_code ec;
    fs::create_directories(s.root, ec);
    const std::wstring name = clone_name(L"Dragon_", s.id);
    auto result = run_process(tool(),
                              L"copy --name " + quote_arg(name) + L" --from " +
                                  quote_arg(t.source.wstring()),
                              true, true, kTimeoutCreate);
    if (!instance_exists(name)) {
      e = describe_failure(result, tr(S_ErrCloneLd) + t.source.wstring()) +
          tr(S_HintLdCopy);
      return false;
    }
    s.provider_ref = name;
    run_process(tool(),
                L"modify --name " + quote_arg(name) + L" --cpu " +
                    std::to_wstring(t.cpu) + L" --memory " +
                    std::to_wstring(t.ram_mb),
                true, true, kTimeoutQuick);
    enable_debug_and_root(name);
    return true;
  }

  bool start(const Template &, Session &s, std::wstring &e) const override {
    auto result = run_process(tool(), L"launch --name " + quote_arg(s.provider_ref),
                              true, true, kTimeoutControl);
    if (!result.ok()) {
      e = describe_failure(result, S_ErrStartLd);
      return false;
    }
    if (wait_for_boot(s.provider_ref))
      clear_screen_lock(s.provider_ref);
    return true;
  }

  bool stop(const Session &s, std::wstring &e) const override {
    const std::wstring name = reference(s);
    if (!instance_exists(name))
      return true;
    auto result = run_process(tool(), L"quit --name " + quote_arg(name), true, true,
                              kTimeoutControl);
    if (!result.ok() && !already_gone(result.output)) {
      e = describe_failure(result, S_ErrStopLd);
      return false;
    }
    return true;
  }

  bool transfer(const Session &s, const fs::path &file,
                std::wstring &e) const override {
    run_process(tool(),
                L"adb --name " + quote_arg(s.provider_ref) + L" --command " +
                    quote_arg(L"shell mkdir -p /sdcard/Download/DragonDrop"),
                true, true, kTimeoutQuick);
    const std::wstring remote =
        L"/sdcard/Download/DragonDrop/" + file.filename().wstring();
    auto result = run_process(tool(),
                              L"push --name " + quote_arg(s.provider_ref) +
                                  L" --remote " + quote_arg(remote) + L" --local " +
                                  quote_arg(file.wstring()),
                              true, true, kTimeoutCreate);
    if (!result.ok()) {
      e = describe_failure(result,
                           S_ErrPushAndroid);
      return false;
    }
    return true;
  }

  bool destroy(const Session &s, const AppPaths &p,
               std::wstring &e) const override {
    if (!IVmProvider::destroy(s, p, e))
      return false;
    if (s.mode == LaunchMode::Snapshot)
      return true;
    const std::wstring name = reference(s);
    if (!instance_exists(name))
      return true;
    wait_until_stopped(name);
    auto result = run_process(tool(), L"remove --name " + quote_arg(name), true,
                              true, kTimeoutControl);
    if (instance_exists(name)) {
      e = describe_failure(result, S_ErrDeleteLd);
      return false;
    }
    return true;
  }

  bool running(const Session &s) const override {
    auto result = run_process(tool(),
                              L"isrunning --name " + quote_arg(reference(s)), true,
                              true, kTimeoutQuick);
    return result.ok() && contains_ci(result.output, L"running");
  }

  int instance_index(const std::wstring &name) const {
    auto list = run_process(tool(), L"list2", true, true, kTimeoutQuick);
    if (!list.ok())
      return -1;
    for (const auto &row : split_lines(list.output)) {
      const auto separator = row.find(L',');
      if (separator == std::wstring::npos)
        continue;
      std::wstring entry = row.substr(separator + 1);
      if (const auto next = entry.find(L','); next != std::wstring::npos)
        entry = entry.substr(0, next);
      if (entry != name)
        continue;
      try {
        return std::stoi(row.substr(0, separator));
      } catch (...) {
        return -1;
      }
    }
    return -1;
  }

  static bool set_config_value(std::wstring &json, const std::wstring &key,
                               const std::wstring &value) {
    const std::wstring needle = L"\"" + key + L"\"";
    if (const auto at = json.find(needle); at != std::wstring::npos) {
      const auto colon = json.find(L':', at + needle.size());
      if (colon == std::wstring::npos)
        return false;
      size_t end = colon + 1;
      while (end < json.size() && json[end] != L',' && json[end] != L'}' &&
             json[end] != L'\r' && json[end] != L'\n')
        ++end;
      json.replace(colon + 1, end - colon - 1, L" " + value);
      return true;
    }
    const auto brace = json.find(L'{');
    if (brace == std::wstring::npos)
      return false;
    json.insert(brace + 1, L"\n    " + needle + L": " + value + L",");
    return true;
  }

  bool enable_debug_and_root(const std::wstring &name) const {
    const int index = instance_index(name);
    if (index < 0)
      return false;
    const fs::path config = tool().parent_path() / L"vms" / L"config" /
                            (L"leidian" + std::to_wstring(index) + L".config");
    auto text = read_text(config);
    if (!text)
      return false;
    const bool debug = set_config_value(*text, L"basicSettings.adbDebug", L"1");
    const bool root = set_config_value(*text, L"basicSettings.rootMode", L"true");
    if (!debug && !root)
      return false;
    std::wstring ignored;
    return write_text_atomic(config, *text, ignored);
  }

  ProcessResult adb(const std::wstring &name, const std::wstring &command,
                    unsigned long timeout = kTimeoutQuick) const {
    return run_process(tool(),
                       L"adb --name " + quote_arg(name) + L" --command " +
                           quote_arg(command),
                       true, true, timeout);
  }

  bool wait_for_boot(const std::wstring &name) const {
    for (int attempt = 0; attempt < 90; ++attempt) {
      auto probe = adb(name, L"shell getprop sys.boot_completed");
      if (probe.ok() && last_lines(probe.output, 1) == L"1")
        return true;
      Sleep(2000);
    }
    return false;
  }

  bool screen_locked(const std::wstring &name) const {
    auto files = adb(name, L"shell ls /data/system/");
    for (const wchar_t *marker : {L"locksettings.db", L"gatekeeper.pattern.key",
                                  L"gatekeeper.password.key", L"gesture.key",
                                  L"password.key"})
      if (contains_ci(files.output, marker))
        return true;
    return false;
  }

  void clear_screen_lock(const std::wstring &name) const {
    if (!screen_locked(name))
      return;
    adb(name, L"root", kTimeoutControl);
    Sleep(3000);
    for (const wchar_t *command :
         {L"shell rm -f /data/system/gesture.key",
          L"shell rm -f /data/system/password.key",
          L"shell rm -f /data/system/gatekeeper.pattern.key",
          L"shell rm -f /data/system/gatekeeper.password.key",
          L"shell rm -f /data/system/locksettings.db",
          L"shell rm -f /data/system/locksettings.db-wal",
          L"shell rm -f /data/system/locksettings.db-shm",
          L"shell settings put secure lockscreen.disabled 1",
          L"shell settings delete secure lock_pattern_autolock",
          L"shell settings delete secure lockscreen.password_type",
          L"shell settings delete secure lockscreen.password_salt"})
      adb(name, command);
    adb(name, L"shell stop", kTimeoutControl);
    adb(name, L"shell start", kTimeoutControl);
    wait_for_boot(name);
  }

  std::vector<std::wstring> instance_names() const {
    std::vector<std::wstring> names;
    if (!detect().available)
      return names;
    auto list = run_process(tool(), L"list2", true, true, kTimeoutQuick);
    if (!list.ok())
      return names;
    for (const auto &row : split_lines(list.output)) {
      const auto separator = row.find(L',');
      if (separator == std::wstring::npos)
        continue;
      std::wstring entry = row.substr(separator + 1);
      if (const auto next = entry.find(L','); next != std::wstring::npos)
        entry = entry.substr(0, next);
      if (!entry.empty())
        names.push_back(entry);
    }
    return names;
  }

  bool instance_exists(const std::wstring &name) const {
    if (name.empty())
      return false;
    for (const auto &entry : instance_names())
      if (entry == name)
        return true;
    return false;
  }

  bool instance_running(const std::wstring &name) const {
    if (name.empty() || !detect().available)
      return false;
    auto list = run_process(tool(), L"list2", true, true, kTimeoutQuick);
    if (!list.ok())
      return false;
    for (const auto &row : split_lines(list.output)) {
      const auto fields = split_fields(row);
      if (fields.size() > 4 && fields[1] == name)
        return fields[4] != L"0";
    }
    return false;
  }

  void wait_until_stopped(const std::wstring &name) const {
    for (int attempt = 0; attempt < 30 && instance_running(name); ++attempt)
      Sleep(2000);
  }

  std::wstring reference(const Session &s) const {
    if (!s.provider_ref.empty())
      return s.provider_ref;
    const std::wstring tail = alnum_tail(s.id, 10);
    if (tail.empty())
      return {};
    for (const auto &entry : instance_names())
      if (entry.rfind(L"Dragon", 0) == 0 && alnum_tail(entry, tail.size()) == tail)
        return entry;
    return clone_name(L"Dragon_", s.id);
  }

  std::vector<VmCandidate> discover() const override {
    std::vector<VmCandidate> found;
    if (!detect().available)
      return found;
    auto list = run_process(tool(), L"list2", true, true, kTimeoutQuick);
    if (!list.ok())
      return found;
    for (const auto &line : split_lines(list.output)) {
      const auto separator = line.find(L',');
      if (separator == std::wstring::npos)
        continue;
      const std::wstring index = line.substr(0, separator);
      std::wstring name = line.substr(separator + 1);
      if (const auto next = name.find(L','); next != std::wstring::npos)
        name = name.substr(0, next);
      if (index.empty() || name.empty() || name.rfind(L"Dragon_", 0) == 0)
        continue;
      found.push_back({name, index, Provider::LDPlayer, L"Android"});
    }
    return found;
  }

  bool supports_create() const override { return true; }

  bool create(const CreateSpec &spec, Template &out,
              std::wstring &e) const override {
    if (!detect().available) {
      e = tr(S_ErrLdMissing);
      return false;
    }
    auto made = run_process(tool(), L"add --name " + quote_arg(spec.name), true, true,
                            kTimeoutCreate);
    if (!made.ok()) {
      e = describe_failure(made, S_ErrCreateLd);
      return false;
    }
    run_process(tool(),
                L"modify --name " + quote_arg(spec.name) + L" --cpu " +
                    std::to_wstring(spec.cpu) + L" --memory " +
                    std::to_wstring(spec.ram_mb) + L" --resolution 1280,720,240",
                true, true, kTimeoutQuick);
    out.provider = Provider::LDPlayer;
    out.source = spec.name;
    out.name = spec.name;
    out.os = L"Android";
    out.cpu = spec.cpu;
    out.ram_mb = spec.ram_mb;
    out.offline = false;
    return true;
  }
};

} // namespace

bool IVmProvider::destroy(const Session &s, const AppPaths &p,
                          std::wstring &e) const {
  if (!is_descendant(s.root, p.sessions)) {
    e = tr(S_ErrUnsafePath);
    return false;
  }
  return true;
}

bool IVmProvider::create(const CreateSpec &, Template &, std::wstring &e) const {
  e = tr(S_ErrNoCreate);
  return false;
}

std::wstring describe_failure(const ProcessResult &r, std::wstring_view action) {
  std::wstring message(action);
  if (r.timed_out)
    message += tr(S_ErrTimedOut);
  else if (!r.error.empty())
    message += L" : " + r.error;
  else
    message += tr(S_ErrCode) + exit_code_text(r.exit_code) + L").";
  if (const auto tail = last_lines(r.output, 2); !tail.empty())
    message += L" - " + tail;
  return message;
}

std::unique_ptr<IVmProvider> make_provider(Provider p) {
  switch (p) {
  case Provider::VMware:
    return std::make_unique<VMwareProvider>();
  case Provider::VirtualBox:
    return std::make_unique<VBoxProvider>();
  case Provider::LDPlayer:
    return std::make_unique<LDProvider>();
  default:
    return nullptr;
  }
}

std::vector<ProviderStatus> detect_all() {
  std::vector<ProviderStatus> r;
  for (auto p : {Provider::VMware, Provider::VirtualBox, Provider::LDPlayer})
    r.push_back(make_provider(p)->detect());
  return r;
}

std::optional<fs::path> winget_path() {
  return find_executable(
      {join(env(L"LOCALAPPDATA"), L"Microsoft\\WindowsApps\\winget.exe"),
       join(env(L"ProgramFiles"), L"WindowsApps\\winget.exe")});
}

bool install_provider(Provider p, std::wstring &error) {
  auto provider = make_provider(p);
  if (!provider) {
    error = tr(S_ToastUnknownProvider);
    return false;
  }
  const std::wstring package = provider->package_id();
  const auto tool = winget_path();
  if (package.empty() || !tool) {
    error = tr(S_ErrNoSilentInstall);
    return false;
  }
  auto result = run_process(*tool,
                            L"install --id " + quote_arg(package) +
                                L" --exact --source winget --silent "
                                L"--accept-source-agreements "
                                L"--accept-package-agreements "
                                L"--disable-interactivity",
                            true, true, kTimeoutInstall);
  if (result.ok() || contains_ci(result.output, L"already installed"))
    return true;
  error = describe_failure(result, S_ErrInstall);
  return false;
}

std::vector<VmCandidate> discover_all() {
  std::vector<VmCandidate> r;
  for (auto p : {Provider::VMware, Provider::VirtualBox, Provider::LDPlayer}) {
    auto found = make_provider(p)->discover();
    r.insert(r.end(), found.begin(), found.end());
  }
  return r;
}

} // namespace dvm
