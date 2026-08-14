#include "ui.hpp"
#include "net.hpp"
#include "providers.hpp"
#include "strings.hpp"
#include "ui_render.hpp"
#include "version.hpp"
#include <algorithm>
#include <atomic>
#include <dwmapi.h>
#include <functional>
#include <memory>
#include <shellapi.h>
#include <shobjidl.h>
#include <thread>
#include <unordered_map>
#include <vector>
#include <windows.h>
#include <windowsx.h>

#include <mmsystem.h>

namespace dvm {
using namespace dvm::ui;
namespace {

constexpr UINT WM_JOB_DONE = WM_APP + 1;
constexpr UINT WM_JOB_STEP = WM_APP + 2;
constexpr UINT_PTR TIMER_FRAME = 1;
constexpr UINT_PTR TIMER_CHIME = 2;
constexpr UINT_PTR TIMER_EXIT = 3;
constexpr UINT CHIME_DELAY_MS = 1300;
constexpr UINT CHIME_TAIL_MS = 740;
constexpr wchar_t kBrandUrl[] = L"https://www.github.com/Leksa667";
constexpr int kAppIcon = 101;

std::vector<BYTE> g_chime;

void play_chime(bool reversed) {
  constexpr int rate = 44100;
  constexpr float duration = 0.72f;
  constexpr int samples = static_cast<int>(rate * duration);
  constexpr int data_bytes = samples * 2;
  g_chime.clear();
  g_chime.reserve(44 + data_bytes);
  const auto bytes = [](auto value, int count, std::vector<BYTE> &out) {
    for (int i = 0; i < count; ++i)
      out.push_back(static_cast<BYTE>((value >> (i * 8)) & 0xFF));
  };
  const auto tag = [](const char *value, std::vector<BYTE> &out) {
    for (int i = 0; i < 4; ++i)
      out.push_back(static_cast<BYTE>(value[i]));
  };
  tag("RIFF", g_chime);
  bytes(36 + data_bytes, 4, g_chime);
  tag("WAVE", g_chime);
  tag("fmt ", g_chime);
  bytes(16, 4, g_chime);
  bytes(1, 2, g_chime);
  bytes(1, 2, g_chime);
  bytes(rate, 4, g_chime);
  bytes(rate * 2, 4, g_chime);
  bytes(2, 2, g_chime);
  bytes(16, 2, g_chime);
  tag("data", g_chime);
  bytes(data_bytes, 4, g_chime);
  for (int i = 0; i < samples; ++i) {
    const float t = static_cast<float>(i) / rate;
    const float attack = std::min(1.0f, t / 0.055f);
    const float release = std::clamp((duration - t) / 0.42f, 0.0f, 1.0f);
    const float envelope = attack * release * release;
    const float shimmer = 0.58f * std::sin(2.0f * 3.14159265f * 523.25f * t) +
                          0.27f * std::sin(2.0f * 3.14159265f * 659.25f * t) +
                          0.15f * std::sin(2.0f * 3.14159265f * 783.99f * t);
    const short sample = static_cast<short>(shimmer * envelope * 5600.0f);
    bytes(static_cast<unsigned short>(sample), 2, g_chime);
  }
  if (reversed)
    for (int left = 44, right = 44 + data_bytes - 2; left < right;
         left += 2, right -= 2) {
      std::swap(g_chime[left], g_chime[right]);
      std::swap(g_chime[left + 1], g_chime[right + 1]);
    }
  PlaySoundW(reinterpret_cast<LPCWSTR>(g_chime.data()), nullptr,
             SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

enum : int {
  W_NONE = 0,
  W_MINIMIZE = 1,
  W_MAXIMIZE,
  W_CLOSE,
  W_NAV_MACHINES = 10,
  W_NAV_SESSION,
  W_NAV_DIAGNOSTICS,
  W_IMPORT = 20,
  W_REFRESH,
  W_LAUNCH,
  W_STOP,
  W_CLEAN,
  W_EXCHANGE,
  W_LOG,
  W_DATA,
  W_GOTO_MACHINES,
  W_CREATE,
  W_DETECT,
  W_LANG,
  W_BRAND,
  W_ENGINE = 100,
  W_ENGINE_LINK = 110,
  W_IMAGE = 130,
  W_PANEL_OK = 60,
  W_PANEL_CANCEL,
  W_PANEL_ISO,
  W_PANEL_OFFLINE,
  W_PANEL_ENGINE = 70,
  W_PANEL_OS = 80,
  W_PANEL_MODE = 90,
  W_CARD = 1000,
  W_CARD_EDIT = 2000,
  W_CARD_REMOVE = 3000
};

enum : int { ID_EDIT_NAME = 500, ID_EDIT_CPU, ID_EDIT_RAM, ID_EDIT_DISK, ID_EDIT_SEARCH };

enum class View { Machines, Session, Diagnostics };
enum class Kind { Primary, Secondary, Danger, Ghost, Caption, Flag };
enum class Job { None, Launch, Stop, Clean, Detect, Create, Drop, Probe, Install, Download };
enum class PanelKind { None, Create, Edit };

struct Button {
  int id = 0;
  std::wstring label;
  wchar_t icon = 0;
  Kind kind = Kind::Secondary;
  bool enabled = true;
  D2D1_RECT_F rect{};
};

struct Zone {
  int id = 0;
  D2D1_RECT_F rect{};
  bool focusable = true;
};

struct Panel {
  PanelKind kind = PanelKind::None;
  Provider provider = Provider::VirtualBox;
  int os_index = 0;
  fs::path iso;
  bool offline = false;
  LaunchMode mode = LaunchMode::Clone;
  std::wstring template_id;
  D2D1_RECT_F rect{};
  HWND name = nullptr, cpu = nullptr, ram = nullptr, disk = nullptr;
};

struct App {
  Store *store = nullptr;
  HWND window = nullptr;
  Renderer render;
  unsigned dpi = 96;

  View view = View::Machines;
  std::vector<Template> items;
  std::vector<int> visible;
  std::wstring filter;
  std::optional<Session> session;
  std::vector<ProviderStatus> engines;
  int selected = -1;

  std::vector<Zone> zones;
  std::vector<Button> buttons;
  std::unordered_map<int, theme::Anim> hover;
  D2D1_RECT_F body{};
  bool layout_dirty = true;

  Panel panel;
  HWND search = nullptr;
  HFONT font = nullptr;
  HBRUSH field_brush = nullptr;

  int hot = W_NONE;
  int pressed = W_NONE;
  int focused = W_NONE;
  bool keyboard = false;

  theme::Anim view_shift, busy_alpha, toast_alpha, drop_alpha, scroll_anim,
      panel_alpha;
  float scroll_target = 0.0f;
  float scroll_max = 0.0f;
  float spinner = 0.0f;

  std::wstring toast;
  bool toast_error = false;
  DWORD toast_expiry = 0;
  std::wstring step;

  std::atomic<bool> busy{false};
  Job job = Job::None;
  bool timer_on = false;
  bool closing = false;
  fs::path pending_iso;
  LARGE_INTEGER frequency{}, previous{};
};

D2D1_RECT_F rect_of(float x, float y, float w, float h) {
  return D2D1::RectF(x, y, x + w, y + h);
}

D2D1_RECT_F inset(const D2D1_RECT_F &r, float x, float y) {
  return D2D1::RectF(r.left + x, r.top + y, r.right - x, r.bottom - y);
}

bool inside(const D2D1_RECT_F &r, float x, float y) {
  return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}

float width_of(const D2D1_RECT_F &r) { return r.right - r.left; }
float height_of(const D2D1_RECT_F &r) { return r.bottom - r.top; }

D2D1_COLOR_F provider_color(Provider p) {
  switch (p) {
  case Provider::VMware:
    return theme::vmware;
  case Provider::VirtualBox:
    return theme::vbox;
  case Provider::LDPlayer:
    return theme::ldplayer;
  default:
    return theme::text_faint;
  }
}

const wchar_t *state_label(SessionState s) {
  switch (s) {
  case SessionState::Creating:
    return tr(S_StateCreating);
  case SessionState::Running:
    return tr(S_StateRunning);
  case SessionState::Stopped:
    return tr(S_StateStopped);
  case SessionState::Kept:
    return tr(S_StateKept);
  default:
    return tr(S_StateFailed);
  }
}

D2D1_COLOR_F state_color(SessionState s) {
  switch (s) {
  case SessionState::Running:
    return theme::accent;
  case SessionState::Creating:
    return theme::info;
  case SessionState::Failed:
    return theme::danger;
  default:
    return theme::warn;
  }
}

float hover_of(App &a, int id) {
  auto it = a.hover.find(id);
  return it == a.hover.end() ? 0.0f : it->second.value;
}

void push_zone(App &a, int id, const D2D1_RECT_F &r, bool focusable = true) {
  a.zones.push_back({id, r, focusable});
}

void notify(App &a, std::wstring message, bool error = false) {
  append_log(a.store->paths(), message);
  a.toast = std::move(message);
  a.toast_error = error;
  a.toast_expiry = GetTickCount() + 7000;
  a.toast_alpha.target = 1.0f;
}

bool matches_filter(const Template &t, const std::wstring &needle) {
  if (needle.empty())
    return true;
  auto lower = [](std::wstring v) {
    for (auto &c : v)
      c = static_cast<wchar_t>(towlower(c));
    return v;
  };
  const std::wstring key = lower(needle);
  return lower(t.name).find(key) != std::wstring::npos ||
         lower(provider_name(t.provider)).find(key) != std::wstring::npos ||
         lower(t.os).find(key) != std::wstring::npos;
}

void rebuild_visible(App &a) {
  const std::wstring previous =
      a.selected >= 0 && a.selected < static_cast<int>(a.visible.size())
          ? a.items[static_cast<size_t>(a.visible[static_cast<size_t>(a.selected)])].id
          : L"";
  a.visible.clear();
  for (size_t i = 0; i < a.items.size(); ++i)
    if (matches_filter(a.items[i], a.filter))
      a.visible.push_back(static_cast<int>(i));
  a.selected = -1;
  if (!previous.empty())
    for (size_t i = 0; i < a.visible.size(); ++i)
      if (a.items[static_cast<size_t>(a.visible[i])].id == previous)
        a.selected = static_cast<int>(i);
  if (a.selected < 0 && !a.visible.empty())
    a.selected = 0;
  a.layout_dirty = true;
}

const Template *selected_template(App &a) {
  if (a.selected < 0 || a.selected >= static_cast<int>(a.visible.size()))
    return nullptr;
  return &a.items[static_cast<size_t>(a.visible[static_cast<size_t>(a.selected)])];
}

void reload(App &a) {
  a.items = a.store->load_templates();
  a.session = a.store->load_session();
  rebuild_visible(a);
}

const Template *template_of(App &a, const Session &s) {
  for (const auto &t : a.items)
    if (t.id == s.template_id)
      return &t;
  return nullptr;
}

Provider provider_of(App &a, const Session &s) {
  if (s.provider != Provider::Unknown)
    return s.provider;
  if (const Template *t = template_of(a, s))
    return t->provider;
  return Provider::Unknown;
}

float button_width(App &a, const Button &b) {
  if (b.kind == Kind::Caption)
    return 46.0f;
  if (b.kind == Kind::Flag)
    return 56.0f;
  float w = 34.0f + a.render.text_width(b.label, FontBodyStrong);
  if (b.icon)
    w += 24.0f;
  return std::max(w, 92.0f);
}

void place_row(App &a, std::vector<Button> row, float right, float top,
               float height) {
  for (auto it = row.rbegin(); it != row.rend(); ++it) {
    const float w = button_width(a, *it);
    it->rect = rect_of(right - w, top, w, height);
    right -= w + 10.0f;
    a.buttons.push_back(*it);
    if (it->enabled)
      push_zone(a, it->id, it->rect);
  }
}

void layout_machines(App &a, const D2D1_RECT_F &area) {
  const float row = theme::card_h + theme::gap;
  const float total = static_cast<float>(a.visible.size()) * row;
  a.scroll_max = std::max(0.0f, total - height_of(area));
  a.scroll_target = std::clamp(a.scroll_target, 0.0f, a.scroll_max);
  const float offset = a.scroll_anim.value;
  for (size_t i = 0; i < a.visible.size(); ++i) {
    const float y = area.top + static_cast<float>(i) * row - offset;
    if (y > area.bottom || y + theme::card_h < area.top)
      continue;
    const D2D1_RECT_F card =
        D2D1::RectF(area.left, y, area.right, y + theme::card_h);
    const int id = W_CARD + static_cast<int>(i);
    push_zone(a, id, card);
    if (a.selected == static_cast<int>(i) || a.hot == id ||
        a.hot == W_CARD_EDIT + static_cast<int>(i) ||
        a.hot == W_CARD_REMOVE + static_cast<int>(i)) {
      push_zone(a, W_CARD_EDIT + static_cast<int>(i),
                rect_of(card.right - 92.0f, y + 27.0f, 32.0f, 32.0f), false);
      push_zone(a, W_CARD_REMOVE + static_cast<int>(i),
                rect_of(card.right - 54.0f, y + 27.0f, 32.0f, 32.0f), false);
    }
  }
}

void layout_panel(App &a) {
  const D2D1_SIZE_F size = a.render.size();
  const bool creating = a.panel.kind == PanelKind::Create;
  const float w = 560.0f;
  const float h = creating ? 576.0f : 336.0f;
  const float left = (size.width - w) * 0.5f;
  const float top = std::max(theme::caption_h + 12.0f, (size.height - h) * 0.5f);
  a.panel.rect = rect_of(left, top, w, h);

  float y = top + 74.0f;
  if (creating) {
    for (int i = 0; i < 3; ++i)
      push_zone(a, W_PANEL_ENGINE + i,
                rect_of(left + 32.0f + static_cast<float>(i) * 168.0f, y, 158.0f,
                        38.0f));
    y += 68.0f;
  }
  y += 46.0f;
  if (creating) {
    y += 22.0f;
    for (int i = 0; i < 3; ++i)
      push_zone(a, W_PANEL_OS + i,
                rect_of(left + 32.0f + static_cast<float>(i) * 168.0f, y, 158.0f,
                        38.0f));
    y += 60.0f;
  } else {
    y += 22.0f;
    for (int i = 0; i < 2; ++i)
      push_zone(a, W_PANEL_MODE + i,
                rect_of(left + 32.0f + static_cast<float>(i) * 168.0f, y, 158.0f,
                        38.0f));
    y += 60.0f;
  }
  y += 68.0f;
  if (creating) {
    push_zone(a, W_PANEL_ISO, rect_of(left + w - 152.0f, y, 120.0f, 36.0f));
    y += 52.0f;
    const auto &catalog = os_catalog();
    for (size_t i = 0; i < catalog.size() && i < 6; ++i)
      push_zone(a, W_IMAGE + static_cast<int>(i),
                rect_of(left + 32.0f + static_cast<float>(i % 3) * 168.0f,
                        y + 18.0f + static_cast<float>(i / 3) * 34.0f, 158.0f,
                        28.0f));
    y += 90.0f;
  }
  push_zone(a, W_PANEL_OFFLINE, rect_of(left + 32.0f, y, 260.0f, 30.0f));

  const float bottom = top + h - 30.0f;
  std::vector<Button> row;
  row.push_back({W_PANEL_CANCEL, tr(S_Cancel), 0, Kind::Ghost, true, {}});
  row.push_back({W_PANEL_OK,
                 creating ? tr(S_Create) : tr(S_Edit),
                 creating ? icon::add : icon::check, Kind::Primary, true, {}});
  place_row(a, std::move(row), left + w - 32.0f, bottom - 42.0f, 42.0f);
}

void build_layout(App &a) {
  if (!a.render.ready())
    return;
  a.zones.clear();
  a.buttons.clear();
  const D2D1_SIZE_F size = a.render.size();

  float x = size.width;
  const wchar_t glyphs[3] = {icon::close,
                             IsZoomed(a.window) ? icon::restore : icon::maximize,
                             icon::minimize};
  const int ids[3] = {W_CLOSE, W_MAXIMIZE, W_MINIMIZE};
  for (int i = 0; i < 3; ++i) {
    Button b;
    b.id = ids[i];
    b.icon = glyphs[i];
    b.kind = Kind::Caption;
    b.rect = rect_of(x - 46.0f, 0.0f, 46.0f, theme::caption_h);
    x -= 46.0f;
    a.buttons.push_back(b);
    push_zone(a, b.id, b.rect, false);
  }

  if (a.panel.kind != PanelKind::None) {
    layout_panel(a);
    return;
  }

  push_zone(a, W_BRAND, rect_of(26.0f, 26.0f, 40.0f, 40.0f));

  const int nav_ids[3] = {W_NAV_MACHINES, W_NAV_SESSION, W_NAV_DIAGNOSTICS};
  for (int i = 0; i < 3; ++i)
    push_zone(a, nav_ids[i],
              rect_of(14.0f, 116.0f + static_cast<float>(i) * 48.0f,
                      theme::rail_w - 28.0f, 42.0f));
  push_zone(a, W_LOG,
            rect_of(14.0f, size.height - 60.0f, theme::rail_w - 28.0f, 40.0f));

  Button flag;
  flag.id = W_LANG;
  flag.kind = Kind::Flag;
  flag.rect = rect_of(size.width - 3.0f * 46.0f - 56.0f, 3.0f, 56.0f,
                      theme::caption_h - 6.0f);
  a.buttons.push_back(flag);
  push_zone(a, W_LANG, flag.rect);

  const float left = theme::rail_w + theme::pad;
  const float right = size.width - theme::pad;
  const float header_top = theme::caption_h + 14.0f;
  const float header_h = 46.0f;

  std::vector<Button> actions;
  const bool idle = !a.busy.load();
  if (a.view == View::Machines) {
    actions.push_back({W_DETECT, tr(S_Detect), icon::refresh, Kind::Ghost, idle, {}});
    actions.push_back({W_IMPORT, tr(S_Import), icon::folder, Kind::Ghost, idle, {}});
    actions.push_back({W_CREATE, tr(S_Create), icon::add, Kind::Secondary, idle, {}});
    actions.push_back({W_LAUNCH, tr(S_LaunchSession), icon::play, Kind::Primary,
                       idle && a.selected >= 0 && !a.session.has_value(), {}});
  } else if (a.view == View::Session) {
    const bool has = a.session.has_value();
    actions.push_back(
        {W_EXCHANGE, tr(S_OpenExchange), icon::folder, Kind::Ghost, idle && has, {}});
    actions.push_back({W_STOP, tr(S_Stop), icon::stop, Kind::Secondary, idle && has, {}});
    actions.push_back({W_CLEAN, tr(S_Clean), icon::trash, Kind::Danger, idle && has, {}});
  } else {
    actions.push_back({W_DATA, tr(S_DataFolder), icon::folder, Kind::Ghost, true, {}});
    actions.push_back(
        {W_REFRESH, tr(S_RunTestAgain), icon::refresh, Kind::Secondary, idle, {}});
  }
  place_row(a, std::move(actions), right, header_top, header_h);

  a.body = D2D1::RectF(left, header_top + header_h + 26.0f, right,
                       size.height - theme::footer_h - 8.0f);
  if (a.view == View::Machines) {
    a.body.top += 50.0f;
    if (!a.visible.empty())
      layout_machines(a, a.body);
    else
      a.scroll_max = 0.0f;
  } else {
    a.scroll_max = 0.0f;
  }

  if (a.view == View::Diagnostics) {
    const Provider order[3] = {Provider::VMware, Provider::VirtualBox,
                               Provider::LDPlayer};
    for (size_t i = 0; i < a.engines.size() && i < 3; ++i) {
      if (a.engines[i].available)
        continue;
      const float top = a.body.top + static_cast<float>(i) * 82.0f;
      if (idle)
        push_zone(a, W_ENGINE + static_cast<int>(i),
                  rect_of(a.body.right - 246.0f, top + 20.0f, 124.0f, 34.0f));
      auto provider = make_provider(order[i]);
      if (!provider)
        continue;
      const std::wstring url = provider->website();
      const float width =
          std::min(a.render.text_width(url, FontCaption) + 4.0f,
                   a.body.right - 270.0f - (a.body.left + 68.0f));
      push_zone(a, W_ENGINE_LINK + static_cast<int>(i),
                rect_of(a.body.left + 68.0f, top + 38.0f, width, 22.0f), false);
    }
  }

  if (a.view == View::Session && !a.session)
    push_zone(a, W_GOTO_MACHINES,
              rect_of((a.body.left + a.body.right) * 0.5f - 110.0f,
                      (a.body.top + a.body.bottom) * 0.5f + 74.0f, 220.0f, 44.0f));
}

void ensure_layout(App &a) {
  if (!a.layout_dirty)
    return;
  build_layout(a);
  a.layout_dirty = false;
}

const Button *button_by_id(App &a, int id) {
  for (const auto &b : a.buttons)
    if (b.id == id)
      return &b;
  return nullptr;
}

int hit_test(App &a, float x, float y) {
  for (auto it = a.zones.rbegin(); it != a.zones.rend(); ++it) {
    if (it->id >= W_CARD && !inside(a.body, x, y))
      continue;
    if (inside(it->rect, x, y))
      return it->id;
  }
  return W_NONE;
}

int to_px(App &a, float dip) {
  return static_cast<int>(dip * static_cast<float>(a.dpi) / 96.0f + 0.5f);
}

HWND make_edit(App &a, int id, const std::wstring &text, bool numeric) {
  HWND edit = CreateWindowExW(
      0, L"EDIT", text.c_str(),
      WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | (numeric ? ES_NUMBER : 0),
      0, 0, 10, 10, a.window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
      GetModuleHandleW(nullptr), nullptr);
  if (edit)
    SendMessageW(edit, WM_SETFONT, reinterpret_cast<WPARAM>(a.font), TRUE);
  return edit;
}

std::wstring text_of(HWND edit) {
  if (!edit)
    return {};
  const int length = GetWindowTextLengthW(edit);
  if (length <= 0)
    return {};
  std::wstring value(static_cast<size_t>(length), L'\0');
  GetWindowTextW(edit, value.data(), length + 1);
  return value;
}

unsigned number_of(HWND edit, unsigned fallback) {
  const auto text = text_of(edit);
  try {
    const unsigned long value = std::stoul(text);
    return value ? static_cast<unsigned>(value) : fallback;
  } catch (...) {
    return fallback;
  }
}

void place_control(App &a, HWND control, const D2D1_RECT_F &r) {
  if (!control)
    return;
  MoveWindow(control, to_px(a, r.left), to_px(a, r.top), to_px(a, width_of(r)),
             to_px(a, height_of(r)), TRUE);
}

void position_panel_controls(App &a) {
  if (a.panel.kind == PanelKind::None)
    return;
  const D2D1_RECT_F &p = a.panel.rect;
  const bool creating = a.panel.kind == PanelKind::Create;
  float y = p.top + 74.0f + (creating ? 68.0f : 0.0f);
  place_control(a, a.panel.name,
                rect_of(p.left + 32.0f, y + 20.0f, width_of(p) - 64.0f, 32.0f));
  y += 46.0f + 22.0f + 60.0f;
  const float column = (width_of(p) - 64.0f - 24.0f) / 3.0f;
  place_control(a, a.panel.cpu, rect_of(p.left + 32.0f, y + 20.0f, column, 32.0f));
  place_control(a, a.panel.ram,
                rect_of(p.left + 32.0f + column + 12.0f, y + 20.0f, column, 32.0f));
  if (a.panel.disk)
    place_control(
        a, a.panel.disk,
        rect_of(p.left + 32.0f + (column + 12.0f) * 2.0f, y + 20.0f, column, 32.0f));
}

void position_search(App &a) {
  if (!a.search)
    return;
  const bool shown = a.view == View::Machines && a.panel.kind == PanelKind::None;
  ShowWindow(a.search, shown ? SW_SHOW : SW_HIDE);
  if (!shown)
    return;
  const D2D1_SIZE_F size = a.render.size();
  place_control(a, a.search,
                rect_of(theme::rail_w + theme::pad, theme::caption_h + 86.0f,
                        std::min(320.0f, size.width - theme::rail_w - 260.0f),
                        30.0f));
}

void close_panel(App &a) {
  for (HWND *control : {&a.panel.name, &a.panel.cpu, &a.panel.ram, &a.panel.disk}) {
    if (*control)
      DestroyWindow(*control);
    *control = nullptr;
  }
  a.panel.kind = PanelKind::None;
  a.panel_alpha.target = 0.0f;
  a.layout_dirty = true;
  position_search(a);
  SetFocus(a.window);
}

void open_create_panel(App &a) {
  close_panel(a);
  a.panel = Panel{};
  a.panel.kind = PanelKind::Create;
  a.panel.provider = Provider::VirtualBox;
  for (auto candidate : {Provider::VirtualBox, Provider::VMware, Provider::LDPlayer})
    if (auto provider = make_provider(candidate);
        provider && provider->detect().available) {
      a.panel.provider = candidate;
      break;
    }
  a.panel.name = make_edit(a, ID_EDIT_NAME, L"", false);
  a.panel.cpu = make_edit(a, ID_EDIT_CPU, L"2", true);
  a.panel.ram = make_edit(a, ID_EDIT_RAM, L"4096", true);
  a.panel.disk = make_edit(a, ID_EDIT_DISK, L"60", true);
  a.panel_alpha.target = 1.0f;
  a.layout_dirty = true;
  build_layout(a);
  a.layout_dirty = false;
  position_panel_controls(a);
  position_search(a);
  SetFocus(a.panel.name);
}

void open_edit_panel(App &a) {
  const Template *t = selected_template(a);
  if (!t)
    return;
  close_panel(a);
  a.panel = Panel{};
  a.panel.kind = PanelKind::Edit;
  a.panel.template_id = t->id;
  a.panel.provider = t->provider;
  a.panel.offline = t->offline;
  a.panel.mode = t->mode;
  a.panel.name = make_edit(a, ID_EDIT_NAME, t->name, false);
  a.panel.cpu = make_edit(a, ID_EDIT_CPU, std::to_wstring(t->cpu), true);
  a.panel.ram = make_edit(a, ID_EDIT_RAM, std::to_wstring(t->ram_mb), true);
  a.panel_alpha.target = 1.0f;
  a.layout_dirty = true;
  build_layout(a);
  a.layout_dirty = false;
  position_panel_controls(a);
  position_search(a);
  SetFocus(a.panel.name);
}

void draw_button(App &a, const Button &b) {
  Renderer &r = a.render;
  const float h = hover_of(a, b.id);
  const bool down = a.pressed == b.id;
  const bool ring = a.focused == b.id && a.keyboard;

  if (b.kind == Kind::Caption) {
    const bool danger = b.id == W_CLOSE;
    if (h > 0.01f)
      r.fill(b.rect, theme::alpha(danger ? theme::danger : theme::elevated,
                                  h * (danger ? 0.95f : 0.9f)));
    r.text(glyph(b.icon), b.rect, FontIcon,
           theme::mix(theme::text_dim, theme::text_hi, h), AlignCenter);
    return;
  }

  if (b.kind == Kind::Flag) {
    if (h > 0.01f)
      r.fill_round(b.rect, theme::r_sm, theme::alpha(theme::surface_hover, h));
    const D2D1_RECT_F flag =
        rect_of(b.rect.left + 16.0f, (b.rect.top + b.rect.bottom) * 0.5f - 8.0f,
                24.0f, 16.0f);
    if (language() == Language::French)
      r.flag_france(flag);
    else
      r.flag_uk(flag);
    r.stroke_round(flag, 1.0f, theme::alpha(theme::text_faint, 0.7f), 1.0f);
    if (ring)
      r.stroke_round(b.rect, theme::r_sm, theme::accent_hi, 1.5f);
    return;
  }

  D2D1_COLOR_F fill = theme::surface;
  D2D1_COLOR_F ink = theme::text;
  switch (b.kind) {
  case Kind::Primary:
    fill = theme::mix(theme::accent, theme::accent_hi, h);
    ink = theme::accent_ink;
    break;
  case Kind::Danger:
    fill = theme::mix(theme::danger, theme::danger_hi, h);
    ink = theme::text_hi;
    break;
  case Kind::Secondary:
    fill = theme::mix(theme::surface, theme::surface_active, h);
    ink = theme::text_hi;
    break;
  case Kind::Ghost:
    fill = theme::alpha(theme::surface_hover, h * 0.9f);
    ink = theme::mix(theme::text_dim, theme::text_hi, h);
    break;
  default:
    break;
  }
  if (!b.enabled) {
    fill = theme::alpha(theme::surface, b.kind == Kind::Ghost ? 0.0f : 0.55f);
    ink = theme::text_faint;
  }
  D2D1_RECT_F box = b.rect;
  if (down && b.enabled)
    box = inset(box, 1.0f, 1.0f);
  if (b.enabled && b.kind == Kind::Primary)
    r.shadow(inset(box, 6.0f, 2.0f), theme::r_md, 10.0f, 0.45f * (0.5f + h));
  r.fill_round(box, theme::r_md, fill);
  if (b.kind == Kind::Secondary && b.enabled)
    r.stroke_round(box, theme::r_md, theme::stroke);
  if (ring)
    r.stroke_round(inset(box, -2.5f, -2.5f), theme::r_md + 2.5f, theme::accent_hi,
                   2.0f);

  const float text_w = r.text_width(b.label, FontBodyStrong);
  const float total = text_w + (b.icon ? 24.0f : 0.0f);
  float cursor = (box.left + box.right - total) * 0.5f;
  if (b.icon) {
    r.text(glyph(b.icon), rect_of(cursor, box.top, 18.0f, height_of(box)), FontIcon,
           ink, AlignLeft);
    cursor += 24.0f;
  }
  r.text(b.label, D2D1::RectF(cursor, box.top, box.right, box.bottom),
         FontBodyStrong, ink, AlignLeft);
}

void draw_pill(App &a, const D2D1_RECT_F &r, const std::wstring &label,
               const D2D1_COLOR_F &tint) {
  a.render.fill_round(r, height_of(r) * 0.5f, theme::alpha(tint, 0.16f));
  a.render.text(label, r, FontMicro, tint, AlignCenter);
}

void draw_rail(App &a) {
  Renderer &r = a.render;
  const D2D1_SIZE_F size = r.size();
  r.fill(rect_of(0, 0, theme::rail_w, size.height), theme::rail);
  r.fill(rect_of(theme::rail_w - 1.0f, 0, 1.0f, size.height), theme::stroke);

  const D2D1_RECT_F mark = rect_of(26.0f, 26.0f, 40.0f, 40.0f);
  const float brand = hover_of(a, W_BRAND);
  if (brand > 0.01f)
    r.shadow(inset(mark, 4.0f, 2.0f), 12.0f, 9.0f, 0.45f * brand);
  r.gradient_round(mark, 12.0f, theme::accent_hi, theme::accent);
  if (brand > 0.01f)
    r.fill_round(mark, 12.0f, theme::alpha(theme::text_hi, 0.16f * brand));
  if (a.focused == W_BRAND && a.keyboard)
    r.stroke_round(inset(mark, -2.5f, -2.5f), 14.5f, theme::accent_hi, 2.0f);
  r.text(L"LKS", mark, FontBodyStrong, theme::accent_ink, AlignCenter);
  r.text(L"Dragon VM Tools", rect_of(78.0f, 24.0f, 150.0f, 22.0f), FontSubtitle,
         theme::text_hi);
  r.text(std::wstring(L"v") + DVM_VERSION_STR, rect_of(78.0f, 45.0f, 150.0f, 20.0f),
         FontCaption, theme::text_faint);

  r.text(tr(S_Navigation), rect_of(28.0f, 90.0f, 180.0f, 18.0f), FontMicro,
         theme::text_faint);

  const wchar_t glyphs[3] = {icon::machines, icon::session, icon::diagnostics};
  const Str labels[3] = {S_NavMachines, S_NavSession, S_NavDiagnostics};
  const int ids[3] = {W_NAV_MACHINES, W_NAV_SESSION, W_NAV_DIAGNOSTICS};
  const View views[3] = {View::Machines, View::Session, View::Diagnostics};
  for (int i = 0; i < 3; ++i) {
    const Zone *zone = nullptr;
    for (const auto &z : a.zones)
      if (z.id == ids[i])
        zone = &z;
    if (!zone)
      continue;
    const bool current = a.view == views[i];
    const float h = hover_of(a, ids[i]);
    if (current)
      r.fill_round(zone->rect, theme::r_md, theme::surface_active);
    else if (h > 0.01f)
      r.fill_round(zone->rect, theme::r_md, theme::alpha(theme::surface_hover, h));
    if (current)
      r.fill_round(rect_of(zone->rect.left, zone->rect.top + 11.0f, 3.0f, 20.0f),
                   1.5f, theme::accent);
    if (a.focused == ids[i] && a.keyboard)
      r.stroke_round(zone->rect, theme::r_md, theme::accent_hi, 1.5f);
    const D2D1_COLOR_F ink =
        current ? theme::text_hi : theme::mix(theme::text_dim, theme::text, h);
    r.text(glyph(glyphs[i]),
           rect_of(zone->rect.left + 16.0f, zone->rect.top, 20.0f,
                   height_of(zone->rect)),
           FontIcon, current ? theme::accent : ink);
    r.text(tr(labels[i]),
           D2D1::RectF(zone->rect.left + 46.0f, zone->rect.top, zone->rect.right,
                       zone->rect.bottom),
           FontBodyStrong, ink);
    if (ids[i] == W_NAV_SESSION && a.session)
      r.fill_circle(zone->rect.right - 18.0f,
                    (zone->rect.top + zone->rect.bottom) * 0.5f, 4.0f,
                    state_color(a.session->state));
  }

  const float inner = theme::rail_w - 60.0f;
  const D2D1_RECT_F card =
      rect_of(14.0f, size.height - 196.0f, theme::rail_w - 28.0f, 122.0f);
  r.fill_round(card, theme::r_md, theme::surface);
  r.stroke_round(card, theme::r_md, theme::stroke);
  r.text(tr(S_Status), rect_of(card.left + 16.0f, card.top + 14.0f, inner, 16.0f),
         FontMicro, theme::text_faint);
  const D2D1_RECT_F title =
      rect_of(card.left + 16.0f, card.top + 36.0f, inner, 24.0f);
  if (a.session) {
    r.text(state_label(a.session->state), title, FontSubtitle,
           state_color(a.session->state));
    r.text(a.session->id, rect_of(card.left + 16.0f, card.top + 64.0f, inner, 20.0f),
           FontCaption, theme::text_dim);
    r.paragraph(a.session->provider_ref.empty() ? tr(S_NoCloneCreated)
                                                : tr(S_ActiveClone),
                rect_of(card.left + 16.0f, card.top + 84.0f, inner, 34.0f),
                FontCaption, theme::text_faint);
  } else {
    r.text(tr(S_NoSession), title, FontSubtitle, theme::text);
    r.paragraph(tr(S_HostIntact),
                rect_of(card.left + 16.0f, card.top + 64.0f, inner, 48.0f),
                FontCaption, theme::text_faint);
  }

  for (const auto &z : a.zones) {
    if (z.id != W_LOG)
      continue;
    const float h = hover_of(a, W_LOG);
    if (h > 0.01f)
      r.fill_round(z.rect, theme::r_md, theme::alpha(theme::surface_hover, h));
    r.text(glyph(icon::document),
           rect_of(z.rect.left + 16.0f, z.rect.top, 20.0f, height_of(z.rect)),
           FontIcon, theme::mix(theme::text_faint, theme::text, h));
    r.text(tr(S_Journal),
           D2D1::RectF(z.rect.left + 46.0f, z.rect.top, z.rect.right, z.rect.bottom),
           FontBody, theme::mix(theme::text_faint, theme::text, h));
    if (a.focused == W_LOG && a.keyboard)
      r.stroke_round(z.rect, theme::r_md, theme::accent_hi, 1.5f);
  }
}

void draw_header(App &a) {
  Renderer &r = a.render;
  const float top = theme::caption_h;
  const float x = theme::rail_w + theme::pad;
  const wchar_t *title = a.view == View::Machines  ? tr(S_NavMachines)
                         : a.view == View::Session ? tr(S_NavSession)
                                                   : tr(S_NavDiagnostics);
  const wchar_t *subtitle = a.view == View::Machines  ? tr(S_MachinesSubtitle)
                            : a.view == View::Session ? tr(S_SessionSubtitle)
                                                      : tr(S_DiagnosticsSubtitle);
  r.text(title, rect_of(x, top + 16.0f, 420.0f, 36.0f), FontDisplay, theme::text_hi);
  r.text(subtitle, rect_of(x, top + 50.0f, 620.0f, 22.0f), FontCaption,
         theme::text_dim);
}

void draw_card(App &a, size_t slot, const D2D1_RECT_F &rect) {
  Renderer &r = a.render;
  const Template &t = a.items[static_cast<size_t>(a.visible[slot])];
  const int id = W_CARD + static_cast<int>(slot);
  const bool selected = a.selected == static_cast<int>(slot);
  const float h = hover_of(a, id);
  const bool running = a.session && a.session->template_id == t.id;

  if (selected || h > 0.01f)
    r.shadow(inset(rect, 8.0f, 4.0f), theme::r_lg, 12.0f,
             0.5f * std::max(h, selected ? 1.0f : 0.0f));
  r.fill_round(rect, theme::r_lg,
               selected ? theme::surface_active
                        : theme::mix(theme::surface, theme::surface_hover, h));
  r.stroke_round(rect, theme::r_lg,
                 selected ? theme::alpha(theme::accent, 0.55f) : theme::stroke);
  if (selected)
    r.fill_round(
        rect_of(rect.left + 1.0f, rect.top + 26.0f, 3.0f, height_of(rect) - 52.0f),
        1.5f, theme::accent);

  const D2D1_COLOR_F tint = provider_color(t.provider);
  const D2D1_RECT_F badge =
      rect_of(rect.left + 22.0f, rect.top + 21.0f, 44.0f, 44.0f);
  r.fill_round(badge, 13.0f, theme::alpha(tint, 0.18f));
  r.text(glyph(icon::machines), badge, FontIconLarge, tint, AlignCenter);

  r.text(t.name,
         D2D1::RectF(rect.left + 82.0f, rect.top + 20.0f, rect.right - 200.0f,
                     rect.top + 44.0f),
         FontSubtitle, theme::text_hi);
  std::wstring meta = provider_name(t.provider) + L"   ·   " + t.os + L"   ·   " +
                      std::to_wstring(t.cpu) + L" vCPU   ·   " +
                      std::to_wstring(t.ram_mb) + L" Mo";
  if (t.mode == LaunchMode::Snapshot)
    meta += std::wstring(L"   ·   ") + tr(S_ModeSnapshot);
  if (t.offline)
    meta += L"   ·   offline";
  r.text(meta,
         D2D1::RectF(rect.left + 82.0f, rect.top + 44.0f, rect.right - 130.0f,
                     rect.top + 68.0f),
         FontCaption, theme::text_dim);

  if (running)
    draw_pill(a, rect_of(rect.right - 196.0f, rect.top + 30.0f, 84.0f, 26.0f),
              tr(S_BadgeRunning), state_color(a.session->state));
  else if (slot < 9)
    r.text(std::to_wstring(slot + 1),
           rect_of(rect.right - 120.0f, rect.top + 30.0f, 26.0f, 26.0f), FontCaption,
           theme::text_faint, AlignCenter);

  for (const auto &z : a.zones) {
    const bool is_edit = z.id == W_CARD_EDIT + static_cast<int>(slot);
    const bool is_remove = z.id == W_CARD_REMOVE + static_cast<int>(slot);
    if (!is_edit && !is_remove)
      continue;
    const float rh = hover_of(a, z.id);
    const D2D1_COLOR_F accent = is_remove ? theme::danger : theme::accent;
    r.fill_round(z.rect, theme::r_sm,
                 theme::mix(theme::alpha(theme::elevated, 0.0f),
                            theme::alpha(accent, 0.22f), rh));
    r.text(glyph(is_remove ? icon::unlink : icon::edit), z.rect, FontIcon,
           theme::mix(theme::text_faint, is_remove ? theme::danger_hi : theme::accent_hi,
                      rh),
           AlignCenter);
  }
}

void draw_empty(App &a, const D2D1_RECT_F &area, wchar_t glyph_code,
                const std::wstring &title, const std::wstring &body) {
  Renderer &r = a.render;
  const float cx = (area.left + area.right) * 0.5f;
  const float cy = (area.top + area.bottom) * 0.5f;
  r.fill_round(rect_of(cx - 38.0f, cy - 118.0f, 76.0f, 76.0f), 24.0f,
               theme::alpha(theme::accent, 0.10f));
  r.text(glyph(glyph_code), rect_of(cx - 38.0f, cy - 118.0f, 76.0f, 76.0f),
         FontIconLarge, theme::accent, AlignCenter);
  r.text(title, rect_of(cx - 260.0f, cy - 30.0f, 520.0f, 32.0f), FontTitle,
         theme::text_hi, AlignCenter);
  r.paragraph(body, rect_of(cx - 260.0f, cy + 6.0f, 520.0f, 80.0f), FontBody,
              theme::text_dim, AlignCenter);
}

void draw_machines(App &a) {
  Renderer &r = a.render;
  const D2D1_RECT_F search =
      rect_of(theme::rail_w + theme::pad - 6.0f, theme::caption_h + 82.0f,
              std::min(332.0f, r.size().width - theme::rail_w - 254.0f), 38.0f);
  r.fill_round(search, theme::r_sm, theme::surface);
  r.stroke_round(search, theme::r_sm, theme::stroke);

  if (a.visible.empty()) {
    draw_empty(a, a.body, icon::machines,
               a.items.empty() ? tr(S_EmptyMachinesTitle) : tr(S_SearchPlaceholder),
               a.items.empty() ? tr(S_EmptyMachinesBody) : tr(S_ToastNothingFound));
    return;
  }
  r.push_clip(a.body);
  for (const auto &z : a.zones)
    if (z.id >= W_CARD && z.id < W_CARD_EDIT)
      draw_card(a, static_cast<size_t>(z.id - W_CARD), z.rect);
  r.pop_clip();
  if (a.scroll_max > 1.0f) {
    const float track = height_of(a.body);
    const float thumb = std::max(48.0f, track * track / (track + a.scroll_max));
    const float y = a.body.top + (track - thumb) * a.scroll_anim.value /
                                     std::max(a.scroll_max, 1.0f);
    r.fill_round(rect_of(a.body.right - 4.0f, y, 4.0f, thumb), 2.0f,
                 theme::alpha(theme::stroke_strong, 0.9f));
  }
}

void draw_field(App &a, const D2D1_RECT_F &r, const std::wstring &label,
                const std::wstring &value) {
  a.render.text(label, rect_of(r.left, r.top, width_of(r), 16.0f), FontMicro,
                theme::text_faint);
  a.render.text(value, rect_of(r.left, r.top + 18.0f, width_of(r), 22.0f), FontBody,
                theme::text);
}

void draw_session(App &a) {
  Renderer &r = a.render;
  if (!a.session) {
    draw_empty(a, a.body, icon::session, tr(S_EmptySessionTitle),
               tr(S_EmptySessionBody));
    for (const auto &z : a.zones) {
      if (z.id != W_GOTO_MACHINES)
        continue;
      Button b{W_GOTO_MACHINES, tr(S_SeeMachines), icon::machines, Kind::Secondary,
               true, z.rect};
      draw_button(a, b);
    }
    return;
  }

  const Session &s = *a.session;
  const Template *t = template_of(a, s);
  const Provider kind = provider_of(a, s);
  const D2D1_RECT_F card =
      D2D1::RectF(a.body.left, a.body.top, a.body.right, a.body.top + 176.0f);
  r.shadow(inset(card, 10.0f, 4.0f), theme::r_lg, 14.0f, 0.5f);
  r.fill_round(card, theme::r_lg, theme::surface);
  r.stroke_round(card, theme::r_lg, theme::stroke);

  const D2D1_COLOR_F tint = state_color(s.state);
  r.fill_circle(card.left + 32.0f, card.top + 36.0f, 5.0f, tint);
  r.text(state_label(s.state),
         rect_of(card.left + 48.0f, card.top + 24.0f, 240.0f, 24.0f), FontSubtitle,
         tint);
  r.text(t ? t->name : std::wstring(tr(S_TemplateMissing)),
         D2D1::RectF(card.left + 28.0f, card.top + 50.0f, card.right - 200.0f,
                     card.top + 82.0f),
         FontTitle, theme::text_hi);
  if (kind != Provider::Unknown)
    draw_pill(a, rect_of(card.right - 148.0f, card.top + 26.0f, 120.0f, 26.0f),
              provider_name(kind), provider_color(kind));

  const float column = (width_of(card) - 56.0f) / 4.0f;
  const Str labels[4] = {S_FieldId, S_FieldClone, S_FieldExchange, S_FieldMode};
  const std::wstring values[4] = {
      s.id, s.provider_ref.empty() ? L"-" : s.provider_ref,
      s.exchange.filename().wstring(),
      s.mode == LaunchMode::Snapshot ? tr(S_ModeSnapshot) : tr(S_ModeClone)};
  for (int i = 0; i < 4; ++i)
    draw_field(a,
               rect_of(card.left + 28.0f + column * static_cast<float>(i),
                       card.top + 100.0f, column - 12.0f, 46.0f),
               tr(labels[i]), values[static_cast<size_t>(i)]);

  const D2D1_RECT_F drop =
      D2D1::RectF(a.body.left, card.bottom + 20.0f, a.body.right, a.body.bottom);
  const float glow = a.drop_alpha.value;
  r.fill_round(drop, theme::r_lg,
               theme::mix(theme::alpha(theme::surface, 0.55f),
                          theme::alpha(theme::accent, 0.10f), glow));
  r.stroke_round(drop, theme::r_lg, theme::mix(theme::stroke, theme::accent, glow),
                 1.0f + glow * 1.5f);
  const float cx = (drop.left + drop.right) * 0.5f;
  const float cy = (drop.top + drop.bottom) * 0.5f;
  r.text(glyph(icon::drop), rect_of(cx - 30.0f, cy - 72.0f, 60.0f, 60.0f),
         FontIconLarge, theme::mix(theme::text_faint, theme::accent, glow),
         AlignCenter);
  r.text(tr(S_DropHere), rect_of(cx - 240.0f, cy - 12.0f, 480.0f, 28.0f),
         FontSubtitle, theme::text_hi, AlignCenter);
  r.paragraph(kind == Provider::LDPlayer ? tr(S_DropHintAndroid)
                                         : tr(S_DropHintShared),
              rect_of(cx - 240.0f, cy + 20.0f, 480.0f, 48.0f), FontCaption,
              theme::text_dim, AlignCenter);
}

bool can_install(Provider p) {
  auto provider = make_provider(p);
  return provider && !provider->package_id().empty() && winget_path().has_value();
}

void draw_diagnostics(App &a) {
  Renderer &r = a.render;
  const Provider order[3] = {Provider::VMware, Provider::VirtualBox,
                             Provider::LDPlayer};
  float y = a.body.top;
  for (size_t i = 0; i < a.engines.size() && i < 3; ++i) {
    const D2D1_RECT_F row = D2D1::RectF(a.body.left, y, a.body.right, y + 74.0f);
    r.fill_round(row, theme::r_md, theme::surface);
    r.stroke_round(row, theme::r_md, theme::stroke);
    const bool ok = a.engines[i].available;
    const D2D1_COLOR_F tint = ok ? theme::accent : theme::text_faint;
    const D2D1_RECT_F dot = rect_of(row.left + 20.0f, row.top + 21.0f, 32.0f, 32.0f);
    r.fill_round(dot, 10.0f, theme::alpha(tint, 0.16f));
    r.text(glyph(ok ? icon::check : icon::warning), dot, FontIcon, tint, AlignCenter);
    r.text(provider_name(order[i]),
           rect_of(row.left + 68.0f, row.top + 16.0f, 240.0f, 22.0f), FontBodyStrong,
           theme::text_hi);
    if (ok) {
      r.text(a.engines[i].executable.wstring(),
             D2D1::RectF(row.left + 68.0f, row.top + 38.0f, row.right - 270.0f,
                         row.top + 60.0f),
             FontCaption, theme::text_dim);
    } else {
      for (const auto &z : a.zones) {
        if (z.id != W_ENGINE_LINK + static_cast<int>(i))
          continue;
        auto provider = make_provider(order[i]);
        if (!provider)
          break;
        const float lh = hover_of(a, z.id);
        const D2D1_COLOR_F ink = theme::mix(theme::text_dim, theme::accent_hi, lh);
        r.text(provider->website(), z.rect, FontCaption, ink);
        if (lh > 0.01f)
          r.fill(rect_of(z.rect.left, z.rect.bottom - 3.0f,
                         width_of(z.rect) - 4.0f, 1.0f),
                 theme::alpha(theme::accent_hi, lh));
      }
    }
    draw_pill(a, rect_of(row.right - 110.0f, row.top + 24.0f, 86.0f, 26.0f),
              ok ? tr(S_BadgeDetected) : tr(S_BadgeMissing), tint);
    for (const auto &z : a.zones) {
      if (z.id != W_ENGINE + static_cast<int>(i))
        continue;
      const bool silent = can_install(order[i]);
      Button b{z.id, silent ? tr(S_Install) : tr(S_OfficialSite),
               silent ? icon::add : icon::document,
               silent ? Kind::Secondary : Kind::Ghost, true, z.rect};
      draw_button(a, b);
    }
    y += 82.0f;
  }

  const D2D1_RECT_F paths =
      D2D1::RectF(a.body.left, y + 12.0f, a.body.right,
                  std::max(y + 148.0f, a.body.bottom));
  r.fill_round(paths, theme::r_md, theme::alpha(theme::surface, 0.6f));
  r.stroke_round(paths, theme::r_md, theme::stroke);
  r.text(tr(S_Locations), rect_of(paths.left + 22.0f, paths.top + 18.0f, 260.0f, 18.0f),
         FontMicro, theme::text_faint);
  const auto &p = a.store->paths();
  const Str names[3] = {S_RootLabel, S_SessionsLabel, S_Journal};
  const std::wstring values[3] = {p.root.wstring(), p.sessions.wstring(),
                                  p.log.wstring()};
  for (int i = 0; i < 3; ++i) {
    const float ry = paths.top + 46.0f + static_cast<float>(i) * 28.0f;
    r.text(tr(names[i]), rect_of(paths.left + 22.0f, ry, 110.0f, 22.0f), FontCaption,
           theme::text_dim);
    r.text(values[static_cast<size_t>(i)],
           D2D1::RectF(paths.left + 132.0f, ry, paths.right - 22.0f, ry + 22.0f),
           FontCaption, theme::text);
  }
}

void draw_segment(App &a, int id, const D2D1_RECT_F &rect, const std::wstring &label,
                  bool active) {
  Renderer &r = a.render;
  const float h = hover_of(a, id);
  r.fill_round(rect, theme::r_md,
               active ? theme::alpha(theme::accent, 0.20f)
                      : theme::mix(theme::surface, theme::surface_hover, h));
  r.stroke_round(rect, theme::r_md,
                 active ? theme::alpha(theme::accent, 0.75f) : theme::stroke);
  r.text(label, rect, FontBodyStrong,
         active ? theme::accent_hi : theme::mix(theme::text_dim, theme::text_hi, h),
         AlignCenter);
}

const wchar_t *os_choice(int index) {
  return index == 0 ? L"Windows 11" : index == 1 ? L"Windows 10" : L"Linux";
}

void draw_panel(App &a) {
  Renderer &r = a.render;
  const float fade = a.panel_alpha.value;
  const D2D1_SIZE_F size = r.size();
  r.fill(rect_of(0, 0, size.width, size.height),
         theme::alpha(theme::hex(0x000000), 0.55f * fade));

  const D2D1_RECT_F p = a.panel.rect;
  const bool creating = a.panel.kind == PanelKind::Create;
  r.shadow(inset(p, 14.0f, 6.0f), theme::r_lg, 26.0f, 0.65f);
  r.fill_round(p, theme::r_lg, theme::canvas);
  r.stroke_round(p, theme::r_lg, theme::stroke_strong);
  r.text(creating ? tr(S_CreateTitle) : tr(S_Edit),
         rect_of(p.left + 32.0f, p.top + 26.0f, width_of(p) - 64.0f, 30.0f),
         FontTitle, theme::text_hi);

  auto label = [&](const wchar_t *text, float y) {
    r.text(text, rect_of(p.left + 32.0f, y, width_of(p) - 64.0f, 16.0f), FontMicro,
           theme::text_faint);
  };
  auto field_frame = [&](const D2D1_RECT_F &box) {
    r.fill_round(box, theme::r_sm, theme::surface);
    r.stroke_round(box, theme::r_sm, theme::stroke);
  };

  float y = p.top + 74.0f;
  if (creating) {
    label(tr(S_CreateEngine), y - 20.0f);
    const Provider engines[3] = {Provider::VirtualBox, Provider::VMware,
                                 Provider::LDPlayer};
    for (int i = 0; i < 3; ++i)
      for (const auto &z : a.zones)
        if (z.id == W_PANEL_ENGINE + i)
          draw_segment(a, z.id, z.rect, provider_name(engines[i]),
                       a.panel.provider == engines[i]);
    y += 68.0f;
  }

  label(tr(S_CreateName), y);
  field_frame(rect_of(p.left + 30.0f, y + 18.0f, width_of(p) - 60.0f, 36.0f));
  y += 46.0f;

  if (creating) {
    label(tr(S_CreateOs), y + 6.0f);
    y += 22.0f;
    for (int i = 0; i < 3; ++i)
      for (const auto &z : a.zones)
        if (z.id == W_PANEL_OS + i)
          draw_segment(a, z.id, z.rect, os_choice(i), a.panel.os_index == i);
    y += 60.0f;
  } else {
    label(tr(S_FieldMode), y + 6.0f);
    y += 22.0f;
    const Str modes[2] = {S_ModeClone, S_ModeSnapshot};
    for (int i = 0; i < 2; ++i)
      for (const auto &z : a.zones)
        if (z.id == W_PANEL_MODE + i)
          draw_segment(a, z.id, z.rect, tr(modes[i]),
                       static_cast<int>(a.panel.mode) == i);
    y += 60.0f;
  }

  const float column = (width_of(p) - 64.0f - 24.0f) / 3.0f;
  label(tr(S_CreateCpu), y);
  r.text(tr(S_CreateRam),
         rect_of(p.left + 32.0f + column + 12.0f, y, column, 16.0f), FontMicro,
         theme::text_faint);
  if (creating)
    r.text(tr(S_CreateDisk),
           rect_of(p.left + 32.0f + (column + 12.0f) * 2.0f, y, column, 16.0f),
           FontMicro, theme::text_faint);
  field_frame(rect_of(p.left + 30.0f, y + 18.0f, column + 4.0f, 36.0f));
  field_frame(rect_of(p.left + 30.0f + column + 12.0f, y + 18.0f, column + 4.0f, 36.0f));
  if (creating)
    field_frame(rect_of(p.left + 30.0f + (column + 12.0f) * 2.0f, y + 18.0f,
                        column + 4.0f, 36.0f));
  y += 68.0f;

  if (creating) {
    label(tr(S_CreateIso), y);
    r.text(a.panel.iso.empty() ? tr(S_CreateNoIso)
                               : a.panel.iso.filename().wstring(),
           D2D1::RectF(p.left + 32.0f, y + 18.0f, p.right - 168.0f, y + 54.0f),
           FontBody, a.panel.iso.empty() ? theme::text_faint : theme::text);
    for (const auto &z : a.zones)
      if (z.id == W_PANEL_ISO) {
        Button b{W_PANEL_ISO, tr(S_Browse), 0, Kind::Secondary, true, z.rect};
        draw_button(a, b);
      }
    y += 52.0f;
    label(tr(S_OfficialImages), y);
    const auto &catalog = os_catalog();
    for (size_t i = 0; i < catalog.size() && i < 6; ++i)
      for (const auto &z : a.zones) {
        if (z.id != W_IMAGE + static_cast<int>(i))
          continue;
        const float ih = hover_of(a, z.id);
        const bool direct = catalog[i].downloadable();
        r.fill_round(z.rect, theme::r_sm,
                     theme::mix(theme::surface, theme::surface_active, ih));
        r.stroke_round(z.rect, theme::r_sm,
                       ih > 0.01f ? theme::alpha(theme::accent, 0.6f)
                                  : theme::stroke);
        r.text(glyph(direct ? icon::drop : icon::document),
               rect_of(z.rect.left + 8.0f, z.rect.top, 16.0f,
                       height_of(z.rect)),
               FontIcon,
               theme::mix(theme::text_faint, theme::accent_hi, ih));
        r.text(catalog[i].name,
               D2D1::RectF(z.rect.left + 30.0f, z.rect.top, z.rect.right - 6.0f,
                           z.rect.bottom),
               FontCaption, theme::mix(theme::text_dim, theme::text_hi, ih));
      }
    y += 90.0f;
  }

  for (const auto &z : a.zones) {
    if (z.id != W_PANEL_OFFLINE)
      continue;
    const D2D1_RECT_F box = rect_of(z.rect.left, z.rect.top + 4.0f, 22.0f, 22.0f);
    const float h = hover_of(a, z.id);
    r.fill_round(box, 5.0f,
                 a.panel.offline ? theme::accent
                                 : theme::mix(theme::surface, theme::surface_hover, h));
    r.stroke_round(box, 5.0f,
                   a.panel.offline ? theme::accent_hi : theme::stroke_strong);
    if (a.panel.offline)
      r.text(glyph(icon::check), box, FontIcon, theme::accent_ink, AlignCenter);
    r.text(tr(S_CreateOffline),
           D2D1::RectF(z.rect.left + 34.0f, z.rect.top, z.rect.right, z.rect.bottom),
           FontBody, theme::text);
  }

  for (const auto &b : a.buttons)
    if (b.id == W_PANEL_OK || b.id == W_PANEL_CANCEL)
      draw_button(a, b);
}

void draw_footer(App &a) {
  Renderer &r = a.render;
  const D2D1_SIZE_F size = r.size();
  const D2D1_RECT_F bar = D2D1::RectF(theme::rail_w, size.height - theme::footer_h,
                                      size.width, size.height);
  r.fill(bar, theme::canvas);
  r.fill(rect_of(bar.left, bar.top, width_of(bar), 1.0f), theme::stroke);

  const float busy = a.busy_alpha.value;
  if (busy > 0.01f) {
    const D2D1_RECT_F track =
        rect_of(bar.left + theme::pad, bar.top + 21.0f, 168.0f, 4.0f);
    r.fill_round(track, 2.0f, theme::alpha(theme::stroke_strong, busy));
    const float span = width_of(track) * 0.38f;
    const float t = std::fmod(a.spinner, 1.0f);
    const float x = track.left + (width_of(track) + span) * t - span;
    const D2D1_RECT_F chunk =
        D2D1::RectF(std::max(x, track.left), track.top,
                    std::min(x + span, track.right), track.bottom);
    if (chunk.right > chunk.left)
      r.fill_round(chunk, 2.0f, theme::alpha(theme::accent, busy));
    r.text(a.step,
           D2D1::RectF(track.right + 16.0f, bar.top, bar.right - 20.0f, bar.bottom),
           FontCaption, theme::alpha(theme::text, busy));
    return;
  }

  const float fade = a.toast_alpha.value;
  if (fade > 0.01f && !a.toast.empty()) {
    const D2D1_COLOR_F tint = a.toast_error ? theme::danger : theme::accent;
    r.fill_circle(bar.left + theme::pad + 5.0f, (bar.top + bar.bottom) * 0.5f, 4.0f,
                  theme::alpha(tint, fade));
    r.text(a.toast,
           D2D1::RectF(bar.left + theme::pad + 20.0f, bar.top, bar.right - 20.0f,
                       bar.bottom),
           FontCaption, theme::alpha(theme::text, fade));
    return;
  }
  r.text(tr(S_Ready),
         D2D1::RectF(bar.left + theme::pad, bar.top, bar.right - 20.0f, bar.bottom),
         FontCaption, theme::text_faint);
}

void render(App &a) {
  if (!a.render.ready() && !a.render.create_target(a.window, a.dpi))
    return;
  ensure_layout(a);
  Renderer &r = a.render;
  r.begin();
  const D2D1_SIZE_F size = r.size();
  r.fill(rect_of(theme::rail_w, 0, size.width - theme::rail_w, size.height),
         theme::canvas);
  draw_rail(a);
  draw_header(a);
  const float shift = (1.0f - a.view_shift.value) * 14.0f;
  r.push_clip(D2D1::RectF(a.body.left - theme::pad, a.body.top - 20.0f, size.width,
                          a.body.bottom + 8.0f));
  a.body.top += shift;
  a.body.bottom += shift;
  if (a.view == View::Machines)
    draw_machines(a);
  else if (a.view == View::Session)
    draw_session(a);
  else
    draw_diagnostics(a);
  a.body.top -= shift;
  a.body.bottom -= shift;
  r.pop_clip();
  for (const auto &b : a.buttons)
    if (b.kind != Kind::Caption && b.id != W_PANEL_OK && b.id != W_PANEL_CANCEL)
      draw_button(a, b);
  draw_footer(a);
  if (a.panel.kind != PanelKind::None || a.panel_alpha.value > 0.01f)
    draw_panel(a);
  for (const auto &b : a.buttons)
    if (b.kind == Kind::Caption)
      draw_button(a, b);
  if (!r.end())
    InvalidateRect(a.window, nullptr, FALSE);
}

bool tick(App &a, float dt) {
  bool active = false;
  for (auto &entry : a.hover) {
    entry.second.target = (a.hot == entry.first) ? 1.0f : 0.0f;
    active |= theme::advance(entry.second, dt, 18.0f);
  }
  a.scroll_anim.target = a.scroll_target;
  if (theme::advance(a.scroll_anim, dt, 22.0f)) {
    active = true;
    a.layout_dirty = true;
  }
  active |= theme::advance(a.view_shift, dt, 14.0f);
  active |= theme::advance(a.drop_alpha, dt, 16.0f);
  active |= theme::advance(a.panel_alpha, dt, 16.0f);
  a.busy_alpha.target = a.busy.load() ? 1.0f : 0.0f;
  active |= theme::advance(a.busy_alpha, dt, 10.0f);
  if (a.toast_expiry && GetTickCount() > a.toast_expiry)
    a.toast_alpha.target = 0.0f;
  active |= theme::advance(a.toast_alpha, dt, 8.0f);
  if (a.busy.load()) {
    a.spinner += dt * 0.85f;
    active = true;
  }
  return active;
}

void wake(App &a) {
  if (!a.timer_on) {
    SetTimer(a.window, TIMER_FRAME, 16, nullptr);
    a.timer_on = true;
    QueryPerformanceCounter(&a.previous);
  }
  InvalidateRect(a.window, nullptr, FALSE);
}

std::optional<fs::path> pick_file(HWND owner, const COMDLG_FILTERSPEC *filters,
                                  UINT count) {
  IFileOpenDialog *dialog = nullptr;
  if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                              IID_PPV_ARGS(&dialog))))
    return {};
  dialog->SetFileTypes(count, filters);
  std::optional<fs::path> result;
  if (SUCCEEDED(dialog->Show(owner))) {
    IShellItem *item = nullptr;
    if (SUCCEEDED(dialog->GetResult(&item))) {
      PWSTR path = nullptr;
      if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
        result = path;
        CoTaskMemFree(path);
      }
      item->Release();
    }
  }
  dialog->Release();
  return result;
}

void post_step(App &a, const wchar_t *text) {
  PostMessageW(a.window, WM_JOB_STEP, 0,
               reinterpret_cast<LPARAM>(new std::wstring(text)));
}

void finish(App &a, bool ok, std::wstring message) {
  PostMessageW(a.window, WM_JOB_DONE, ok ? 1 : 0,
               reinterpret_cast<LPARAM>(new std::wstring(std::move(message))));
}

void run_job(App &a, Job job, std::function<void()> body) {
  if (a.busy.load())
    return;
  a.job = job;
  a.busy.store(true);
  a.step = tr(S_StepPreparing);
  a.layout_dirty = true;
  wake(a);
  std::thread(std::move(body)).detach();
}

void import_template(App &a) {
  const COMDLG_FILTERSPEC filters[] = {
      {L"Machines virtuelles", L"*.vmx;*.vbox;*.exe"}, {L"*", L"*.*"}};
  auto path = pick_file(a.window, filters, 2);
  if (!path)
    return;
  Template t;
  t.id = make_id();
  t.source = *path;
  t.name = path->stem().wstring();
  const auto extension = path->extension().wstring();
  if (_wcsicmp(extension.c_str(), L".vmx") == 0) {
    t.provider = Provider::VMware;
  } else if (_wcsicmp(extension.c_str(), L".vbox") == 0) {
    t.provider = Provider::VirtualBox;
  } else if (_wcsicmp(extension.c_str(), L".exe") == 0 &&
             path->wstring().find(L"LDPlayer") != std::wstring::npos) {
    t.provider = Provider::LDPlayer;
    t.source = L"0";
    t.name = L"LDPlayer - 0";
    t.os = L"Android";
  } else {
    notify(a, tr(S_ToastBadFormat), true);
    return;
  }
  auto all = a.store->load_templates();
  all.push_back(t);
  std::wstring error;
  if (!a.store->save_templates(all, error)) {
    notify(a, error, true);
    return;
  }
  reload(a);
  for (size_t i = 0; i < a.visible.size(); ++i)
    if (a.items[static_cast<size_t>(a.visible[i])].id == t.id)
      a.selected = static_cast<int>(i);
  notify(a, tr(S_ToastImported) + t.name);
}

void remove_template(App &a, size_t slot) {
  if (slot >= a.visible.size())
    return;
  if (a.session) {
    notify(a, tr(S_ToastRemoveDuringSession), true);
    return;
  }
  const size_t index = static_cast<size_t>(a.visible[slot]);
  const std::wstring name = a.items[index].name;
  if (MessageBoxW(a.window,
                  (tr(S_ConfirmRemoveLead) + name + tr(S_ConfirmRemoveBody)).c_str(),
                  tr(S_ConfirmRemoveTitle), MB_YESNO | MB_ICONQUESTION) != IDYES)
    return;
  auto all = a.items;
  all.erase(all.begin() + static_cast<long long>(index));
  std::wstring error;
  if (!a.store->save_templates(all, error)) {
    notify(a, error, true);
    return;
  }
  reload(a);
  notify(a, tr(S_ToastRemoved));
}

void launch(App &a) {
  if (a.session) {
    notify(a, tr(S_ToastSessionExists), true);
    a.view = View::Session;
    a.layout_dirty = true;
    return;
  }
  const Template *picked = selected_template(a);
  if (!picked)
    return;
  const Template t = *picked;
  App *app = &a;
  a.view = View::Session;
  a.view_shift.value = 0.0f;
  a.view_shift.target = 1.0f;
  run_job(a, Job::Launch, [app, t]() {
    auto provider = make_provider(t.provider);
    std::wstring error;
    if (!provider) {
      finish(*app, false, tr(S_ToastUnknownProvider));
      return;
    }
    post_step(*app, tr(S_StepChecking));
    if (!provider->validate(t, error)) {
      finish(*app, false, error);
      return;
    }
    Session s;
    s.id = make_id();
    s.template_id = t.id;
    s.provider = t.provider;
    s.mode = t.mode;
    s.root = app->store->paths().sessions / s.id;
    s.exchange = s.root / L"Exchange";
    std::error_code ec;
    fs::create_directories(s.exchange, ec);
    post_step(*app, t.mode == LaunchMode::Snapshot ? tr(S_StepReverting)
                                                   : tr(S_StepCloning));
    if (!provider->clone(t, s, error)) {
      s.state = SessionState::Failed;
      std::wstring ignored;
      app->store->save_session(s, ignored);
      finish(*app, false, error);
      return;
    }
    post_step(*app, tr(S_StepStarting));
    if (!provider->start(t, s, error)) {
      s.state = SessionState::Failed;
      std::wstring ignored;
      app->store->save_session(s, ignored);
      finish(*app, false, error);
      return;
    }
    s.state = SessionState::Running;
    if (!app->store->save_session(s, error)) {
      finish(*app, false, error);
      return;
    }
    finish(*app, true, tr(S_ToastSessionReady));
  });
}

void stop_or_clean(App &a, bool clean) {
  if (!a.session)
    return;
  const Provider kind = provider_of(a, *a.session);
  if (kind == Provider::Unknown) {
    notify(a, tr(S_ToastUnknownProvider), true);
    return;
  }
  if (clean &&
      MessageBoxW(a.window, tr(S_ConfirmCleanBody), tr(S_ConfirmCleanTitle),
                  MB_YESNO | MB_ICONWARNING) != IDYES)
    return;
  App *app = &a;
  Session s = *a.session;
  run_job(a, clean ? Job::Clean : Job::Stop, [app, s, kind, clean]() mutable {
    auto provider = make_provider(kind);
    std::wstring error;
    post_step(*app, tr(S_StepStopping));
    const bool stopped = provider->stop(s, error);
    if (!clean) {
      if (!stopped) {
        finish(*app, false, error);
        return;
      }
      s.state = SessionState::Stopped;
      std::wstring ignored;
      app->store->save_session(s, ignored);
      finish(*app, true, tr(S_ToastSessionStopped));
      return;
    }
    post_step(*app, tr(S_StepDeleting));
    if (!provider->destroy(s, app->store->paths(), error) ||
        !app->store->clear_session(s, error)) {
      finish(*app, false, error);
      return;
    }
    finish(*app, true, tr(S_ToastSessionCleaned));
  });
}

void detect_machines(App &a) {
  App *app = &a;
  run_job(a, Job::Detect, [app]() {
    post_step(*app, tr(S_StepScanning));
    const auto candidates = discover_all();
    auto all = app->store->load_templates();
    unsigned added = 0;
    for (const auto &candidate : candidates) {
      const bool known =
          std::any_of(all.begin(), all.end(), [&](const Template &t) {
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
      all.push_back(t);
      ++added;
    }
    if (!added) {
      finish(*app, true, tr(S_ToastNothingFound));
      return;
    }
    std::wstring error;
    if (!app->store->save_templates(all, error)) {
      finish(*app, false, error);
      return;
    }
    finish(*app, true,
           std::to_wstring(added) + (added > 1 ? tr(S_ToastFoundMany)
                                               : tr(S_ToastFoundOne)));
  });
}

bool valid_name(const std::wstring &name) {
  if (name.empty() || name.size() > 64)
    return false;
  for (wchar_t c : name)
    if (wcschr(L"\\/:*?\"<>|\t\r\n", c))
      return false;
  return true;
}

void submit_panel(App &a) {
  const std::wstring name = text_of(a.panel.name);
  if (name.empty()) {
    notify(a, tr(S_ToastNameRequired), true);
    return;
  }
  if (!valid_name(name)) {
    notify(a, tr(S_ToastNameInvalid), true);
    return;
  }

  if (a.panel.kind == PanelKind::Edit) {
    auto all = a.store->load_templates();
    for (auto &t : all)
      if (t.id == a.panel.template_id) {
        t.name = name;
        t.cpu = std::max(1u, number_of(a.panel.cpu, t.cpu));
        t.ram_mb = std::max(256u, number_of(a.panel.ram, t.ram_mb));
        t.offline = a.panel.offline;
        t.mode = a.panel.mode;
      }
    std::wstring error;
    if (!a.store->save_templates(all, error)) {
      notify(a, error, true);
      return;
    }
    close_panel(a);
    reload(a);
    notify(a, tr(S_ToastRefreshed));
    return;
  }

  for (const auto &t : a.items)
    if (_wcsicmp(t.name.c_str(), name.c_str()) == 0) {
      notify(a, tr(S_ToastNameTaken), true);
      return;
    }

  CreateSpec spec;
  spec.name = name;
  spec.provider = a.panel.provider;
  spec.iso = a.panel.iso;
  spec.os = os_choice(a.panel.os_index);
  spec.cpu = std::max(1u, number_of(a.panel.cpu, 2));
  spec.ram_mb = std::max(256u, number_of(a.panel.ram, 4096));
  spec.disk_gb = std::max(8u, number_of(a.panel.disk, 60));
  spec.offline = a.panel.offline;
  spec.base_folder = a.store->paths().root / L"Machines";
  close_panel(a);

  App *app = &a;
  run_job(a, Job::Create, [app, spec]() {
    post_step(*app, tr(S_StepCreating));
    auto provider = make_provider(spec.provider);
    if (!provider || !provider->supports_create()) {
      finish(*app, false, tr(S_ErrNoCreate));
      return;
    }
    Template created;
    created.id = make_id();
    std::wstring error;
    if (!provider->create(spec, created, error)) {
      finish(*app, false, error);
      return;
    }
    auto all = app->store->load_templates();
    all.push_back(created);
    if (!app->store->save_templates(all, error)) {
      finish(*app, false, error);
      return;
    }
    finish(*app, true, tr(S_ToastCreated) + created.name);
  });
}

void open_path(App &a, const fs::path &path) {
  ShellExecuteW(a.window, L"open", path.c_str(), nullptr, nullptr, SW_SHOW);
}

void drop_files(App &a, HDROP drop) {
  a.drop_alpha.value = 1.0f;
  a.drop_alpha.target = 0.0f;
  if (!a.session) {
    DragFinish(drop);
    a.view = View::Session;
    a.layout_dirty = true;
    notify(a, tr(S_ToastDropWithoutSession), true);
    return;
  }
  if (a.busy.load()) {
    DragFinish(drop);
    notify(a, tr(S_ToastBusy), true);
    return;
  }
  const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
  std::vector<fs::path> sources;
  std::vector<wchar_t> buffer(32768);
  for (UINT i = 0; i < count; ++i) {
    DragQueryFileW(drop, i, buffer.data(), static_cast<UINT>(buffer.size()));
    sources.emplace_back(buffer.data());
  }
  DragFinish(drop);
  if (sources.empty())
    return;

  const Session session = *a.session;
  const Provider kind = provider_of(a, session);
  App *app = &a;
  run_job(a, Job::Drop, [app, sources, session, kind]() {
    post_step(*app, tr(S_StepCopying));
    auto provider = make_provider(kind);
    unsigned copied = 0, failed = 0;
    for (const auto &source : sources) {
      const fs::path destination = session.exchange / source.filename();
      std::error_code ec;
      if (fs::is_directory(source, ec))
        fs::copy(source, destination,
                 fs::copy_options::recursive | fs::copy_options::overwrite_existing,
                 ec);
      else
        fs::copy_file(source, destination, fs::copy_options::overwrite_existing, ec);
      if (ec) {
        ++failed;
        continue;
      }
      ++copied;
      if (provider && kind == Provider::LDPlayer &&
          fs::is_regular_file(destination, ec)) {
        std::wstring error;
        if (!provider->transfer(session, destination, error))
          ++failed;
      }
    }
    finish(*app, failed == 0,
           std::to_wstring(copied) + tr(S_ToastCopiedSuffix) +
               (failed ? L", " + std::to_wstring(failed) + tr(S_ToastFailedSuffix)
                       : L"."));
  });
}

void switch_language(App &a) {
  const Language next =
      language() == Language::French ? Language::English : Language::French;
  set_language(next);
  Settings settings = a.store->load_settings();
  settings.language = next;
  std::wstring error;
  a.store->save_settings(settings, error);
  if (a.search)
    SendMessageW(a.search, EM_SETCUEBANNER, TRUE,
                 reinterpret_cast<LPARAM>(tr(S_SearchPlaceholder)));
  a.layout_dirty = true;
  a.toast.clear();
  a.toast_alpha.target = 0.0f;
}

void set_view(App &a, View view) {
  a.view = view;
  a.view_shift.value = 0.0f;
  a.view_shift.target = 1.0f;
  a.layout_dirty = true;
  position_search(a);
}

void install_engine(App &a, Provider kind) {
  auto provider = make_provider(kind);
  if (!provider)
    return;
  if (!can_install(kind)) {
    open_path(a, provider->website());
    notify(a, tr(S_ErrNoSilentInstall), true);
    return;
  }
  App *app = &a;
  run_job(a, Job::Install, [app, kind]() {
    post_step(*app, tr(S_StepInstalling));
    std::wstring error;
    if (!install_provider(kind, error)) {
      finish(*app, false, error);
      return;
    }
    finish(*app, true, tr(S_ToastInstalled) + provider_name(kind));
  });
}

void download_image(App &a, size_t index) {
  const auto &catalog = os_catalog();
  if (index >= catalog.size())
    return;
  const OsImage image = catalog[index];
  if (!image.downloadable()) {
    open_path(a, image.page);
    notify(a, tr(S_ErrNoDirectDownload));
    return;
  }
  App *app = &a;
  const fs::path folder = a.store->paths().downloads;
  run_job(a, Job::Download, [app, image, folder]() {
    post_step(*app, tr(S_StepResolving));
    ResolvedImage resolved;
    std::wstring error;
    if (!resolve_image(image, resolved, error)) {
      finish(*app, false, error);
      return;
    }
    const fs::path target = folder / resolved.file_name;
    std::error_code ec;

    if (fs::exists(target, ec)) {
      post_step(*app, tr(S_StepVerifying));
      if (resolved.sha256.empty() ||
          sha256_of(target, nullptr) == resolved.sha256) {
        app->pending_iso = target;
        finish(*app, true, tr(S_ToastImageAlready) + resolved.file_name);
        return;
      }
      fs::remove(target, ec);
    }

    auto report = [app](unsigned long long done, unsigned long long total) {
      static thread_local unsigned last = 999;
      const unsigned percent =
          total ? static_cast<unsigned>(done * 100ull / total) : 0u;
      if (percent != last) {
        last = percent;
        app->step = std::wstring(tr(S_StepDownloading)) + L"  " +
                    std::to_wstring(percent) + L" %";
      }
      return true;
    };
    post_step(*app, tr(S_StepDownloading));
    if (!http_download(resolved.url, target, report, error)) {
      finish(*app, false, error);
      return;
    }

    post_step(*app, tr(S_StepVerifying));
    const std::wstring digest = sha256_of(target, nullptr);
    if (resolved.sha256.empty()) {
      append_log(app->store->paths(),
                 L"Downloaded " + resolved.file_name + L" sha256=" + digest);
      app->pending_iso = target;
      finish(*app, true,
             tr(S_ToastImageReady) + resolved.file_name + tr(S_ToastNoChecksum));
      return;
    }
    if (digest != resolved.sha256) {
      fs::remove(target, ec);
      finish(*app, false, tr(S_ErrChecksum));
      return;
    }
    app->pending_iso = target;
    finish(*app, true, tr(S_ToastImageReady) + resolved.file_name);
  });
}

void activate(App &a, int id) {
  if (id >= W_IMAGE && id < W_IMAGE + 6) {
    download_image(a, static_cast<size_t>(id - W_IMAGE));
    return;
  }
  const Provider engine_order[3] = {Provider::VMware, Provider::VirtualBox,
                                    Provider::LDPlayer};
  if (id >= W_ENGINE_LINK && id < W_ENGINE_LINK + 3) {
    if (auto provider = make_provider(engine_order[id - W_ENGINE_LINK]))
      open_path(a, provider->website());
    return;
  }
  if (id >= W_ENGINE && id < W_ENGINE + 3) {
    install_engine(a, engine_order[id - W_ENGINE]);
    return;
  }
  if (id >= W_CARD_REMOVE) {
    remove_template(a, static_cast<size_t>(id - W_CARD_REMOVE));
    return;
  }
  if (id >= W_CARD_EDIT) {
    a.selected = id - W_CARD_EDIT;
    open_edit_panel(a);
    return;
  }
  if (id >= W_CARD) {
    a.selected = id - W_CARD;
    a.layout_dirty = true;
    return;
  }
  if (id >= W_PANEL_MODE && id < W_PANEL_MODE + 2) {
    a.panel.mode = id == W_PANEL_MODE ? LaunchMode::Clone : LaunchMode::Snapshot;
    return;
  }
  if (id >= W_PANEL_OS && id < W_PANEL_OS + 3) {
    a.panel.os_index = id - W_PANEL_OS;
    return;
  }
  if (id >= W_PANEL_ENGINE && id < W_PANEL_ENGINE + 3) {
    const Provider engines[3] = {Provider::VirtualBox, Provider::VMware,
                                 Provider::LDPlayer};
    a.panel.provider = engines[id - W_PANEL_ENGINE];
    a.layout_dirty = true;
    return;
  }
  switch (id) {
  case W_MINIMIZE:
    ShowWindow(a.window, SW_MINIMIZE);
    break;
  case W_MAXIMIZE:
    ShowWindow(a.window, IsZoomed(a.window) ? SW_RESTORE : SW_MAXIMIZE);
    break;
  case W_CLOSE:
    PostMessageW(a.window, WM_CLOSE, 0, 0);
    break;
  case W_NAV_MACHINES:
  case W_GOTO_MACHINES:
    set_view(a, View::Machines);
    break;
  case W_NAV_SESSION:
    set_view(a, View::Session);
    break;
  case W_NAV_DIAGNOSTICS:
    a.engines = detect_all();
    set_view(a, View::Diagnostics);
    break;
  case W_LANG:
    switch_language(a);
    break;
  case W_BRAND:
    ShellExecuteW(a.window, L"open", kBrandUrl, nullptr, nullptr, SW_SHOWNORMAL);
    break;
  case W_IMPORT:
    import_template(a);
    break;
  case W_CREATE:
    open_create_panel(a);
    break;
  case W_DETECT:
    detect_machines(a);
    break;
  case W_REFRESH:
    reload(a);
    a.engines = detect_all();
    notify(a, tr(S_ToastRefreshed));
    break;
  case W_LAUNCH:
    launch(a);
    break;
  case W_STOP:
    stop_or_clean(a, false);
    break;
  case W_CLEAN:
    stop_or_clean(a, true);
    break;
  case W_EXCHANGE:
    if (a.session) {
      std::error_code ec;
      fs::create_directories(a.session->exchange, ec);
      open_path(a, a.session->exchange);
    }
    break;
  case W_LOG:
    open_path(a, a.store->paths().log);
    break;
  case W_DATA:
    open_path(a, a.store->paths().root);
    break;
  case W_PANEL_CANCEL:
    close_panel(a);
    break;
  case W_PANEL_OK:
    submit_panel(a);
    break;
  case W_PANEL_OFFLINE:
    a.panel.offline = !a.panel.offline;
    break;
  case W_PANEL_ISO: {
    const COMDLG_FILTERSPEC filters[] = {{L"Image ISO", L"*.iso"}, {L"*", L"*.*"}};
    if (auto picked = pick_file(a.window, filters, 2))
      a.panel.iso = *picked;
    break;
  }
  default:
    break;
  }
}

void move_focus(App &a, int direction) {
  std::vector<int> order;
  for (const auto &z : a.zones)
    if (z.focusable)
      order.push_back(z.id);
  if (order.empty())
    return;
  auto it = std::find(order.begin(), order.end(), a.focused);
  size_t index = it == order.end()
                     ? (direction > 0 ? 0 : order.size() - 1)
                     : (static_cast<size_t>(std::distance(order.begin(), it)) +
                        order.size() + static_cast<size_t>(direction)) %
                           order.size();
  a.focused = order[index];
  a.keyboard = true;
}

void move_selection(App &a, int delta) {
  if (a.visible.empty())
    return;
  set_view(a, View::Machines);
  a.selected =
      std::clamp(a.selected + delta, 0, static_cast<int>(a.visible.size()) - 1);
  const float row = theme::card_h + theme::gap;
  const float top = static_cast<float>(a.selected) * row;
  const float visible = height_of(a.body);
  if (top < a.scroll_target)
    a.scroll_target = top;
  else if (top + theme::card_h > a.scroll_target + visible)
    a.scroll_target = top + theme::card_h - visible;
  a.scroll_target = std::clamp(a.scroll_target, 0.0f, a.scroll_max);
  a.layout_dirty = true;
}

void on_key(App &a, WPARAM key) {
  const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
  if (a.panel.kind != PanelKind::None) {
    if (key == VK_ESCAPE)
      close_panel(a);
    else if (key == VK_RETURN)
      submit_panel(a);
    return;
  }
  if (ctrl && key == 'O') {
    import_template(a);
    return;
  }
  if (ctrl && key == 'N') {
    open_create_panel(a);
    return;
  }
  if (ctrl && key == 'F') {
    if (a.view != View::Machines)
      set_view(a, View::Machines);
    SetFocus(a.search);
    return;
  }
  if (ctrl && key == 'L') {
    switch_language(a);
    return;
  }
  switch (key) {
  case VK_TAB:
    move_focus(a, (GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1);
    return;
  case VK_DOWN:
    move_selection(a, 1);
    return;
  case VK_UP:
    move_selection(a, -1);
    return;
  case VK_PRIOR:
    move_selection(a, -4);
    return;
  case VK_NEXT:
    move_selection(a, 4);
    return;
  case VK_F2:
    if (a.view == View::Machines && a.selected >= 0)
      open_edit_panel(a);
    return;
  case VK_RETURN:
  case VK_SPACE:
    if (a.focused != W_NONE)
      activate(a, a.focused);
    else if (a.view == View::Machines)
      launch(a);
    return;
  case VK_ESCAPE:
    a.keyboard = false;
    a.focused = W_NONE;
    return;
  case VK_DELETE:
    if (a.view == View::Machines && a.selected >= 0)
      remove_template(a, static_cast<size_t>(a.selected));
    return;
  case VK_F5:
    activate(a, W_REFRESH);
    return;
  default:
    break;
  }
  if (key >= '1' && key <= '9') {
    const int index = static_cast<int>(key - '1');
    if (index < static_cast<int>(a.visible.size())) {
      a.selected = index;
      set_view(a, View::Machines);
    }
  }
}

App *state_of(HWND w) {
  return reinterpret_cast<App *>(GetWindowLongPtrW(w, GWLP_USERDATA));
}

float to_dip(App &a, int value) {
  return static_cast<float>(value) * 96.0f / static_cast<float>(a.dpi);
}

LRESULT hit_frame(App &a, POINT screen) {
  RECT window{};
  GetWindowRect(a.window, &window);
  const int margin = MulDiv(8, static_cast<int>(a.dpi), 96);
  const bool left = screen.x < window.left + margin;
  const bool right = screen.x >= window.right - margin;
  const bool top = screen.y < window.top + margin;
  const bool bottom = screen.y >= window.bottom - margin;
  if (!IsZoomed(a.window)) {
    if (top && left)
      return HTTOPLEFT;
    if (top && right)
      return HTTOPRIGHT;
    if (bottom && left)
      return HTBOTTOMLEFT;
    if (bottom && right)
      return HTBOTTOMRIGHT;
    if (top)
      return HTTOP;
    if (bottom)
      return HTBOTTOM;
    if (left)
      return HTLEFT;
    if (right)
      return HTRIGHT;
  }
  POINT client = screen;
  ScreenToClient(a.window, &client);
  const float x = to_dip(a, client.x);
  const float y = to_dip(a, client.y);
  if (const Button *b = button_by_id(a, W_MAXIMIZE))
    if (inside(b->rect, x, y))
      return HTMAXBUTTON;
  if (a.panel.kind != PanelKind::None)
    return HTCLIENT;
  for (const auto &z : a.zones)
    if (inside(z.rect, x, y))
      return HTCLIENT;
  if (y < theme::caption_h && x > theme::rail_w)
    return HTCAPTION;
  if (y < 90.0f && x < theme::rail_w - 76.0f)
    return HTCAPTION;
  return HTCLIENT;
}

LRESULT CALLBACK window_proc(HWND w, UINT message, WPARAM wp, LPARAM lp) {
  App *app = state_of(w);
  if (message == WM_NCCREATE) {
    app = static_cast<App *>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);
    app->window = w;
    SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
  }
  if (!app)
    return DefWindowProcW(w, message, wp, lp);
  App &a = *app;

  switch (message) {
  case WM_NCCALCSIZE:
    if (wp) {
      auto *params = reinterpret_cast<NCCALCSIZE_PARAMS *>(lp);
      const RECT requested = params->rgrc[0];
      DefWindowProcW(w, message, wp, lp);
      const RECT frame = params->rgrc[0];
      params->rgrc[0] = requested;
      params->rgrc[0].left = frame.left;
      params->rgrc[0].right = frame.right;
      params->rgrc[0].bottom = frame.bottom;
      if (IsZoomed(w))
        params->rgrc[0].top = frame.top;
      return 0;
    }
    break;

  case WM_CREATE: {
    BOOL dark = TRUE;
    DwmSetWindowAttribute(w, 20, &dark, sizeof(dark));
    DWORD corner = 2;
    DwmSetWindowAttribute(w, 33, &corner, sizeof(corner));
    a.dpi = GetDpiForWindow(w);
    a.font = CreateFontW(-MulDiv(11, static_cast<int>(a.dpi), 72), 0, 0, 0,
                         FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                         CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    a.field_brush = CreateSolidBrush(RGB(0x16, 0x1C, 0x25));
    a.render.create_target(w, a.dpi);
    a.engines = detect_all();
    reload(a);
    a.search = CreateWindowExW(
        0, L"EDIT", L"", WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 10, 10, w,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_EDIT_SEARCH)),
        GetModuleHandleW(nullptr), nullptr);
    if (a.search) {
      SendMessageW(a.search, WM_SETFONT, reinterpret_cast<WPARAM>(a.font), TRUE);
      SendMessageW(a.search, EM_SETCUEBANNER, TRUE,
                   reinterpret_cast<LPARAM>(tr(S_SearchPlaceholder)));
    }
    position_search(a);
    a.view_shift.target = 1.0f;
    DragAcceptFiles(w, TRUE);
    ChangeWindowMessageFilterEx(w, WM_DROPFILES, MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(w, WM_COPYDATA, MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(w, 0x0049, MSGFLT_ALLOW, nullptr);
    QueryPerformanceFrequency(&a.frequency);
    wake(a);
    SetTimer(w, TIMER_CHIME, CHIME_DELAY_MS, nullptr);
    SetWindowPos(w, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    return 0;
  }

  case WM_SETCURSOR:
    if (LOWORD(lp) == HTCLIENT &&
        (a.hot == W_BRAND ||
         (a.hot >= W_ENGINE_LINK && a.hot < W_ENGINE_LINK + 3))) {
      SetCursor(LoadCursorW(nullptr, IDC_HAND));
      return TRUE;
    }
    break;

  case WM_CTLCOLOREDIT: {
    auto dc = reinterpret_cast<HDC>(wp);
    SetTextColor(dc, RGB(0xF3, 0xF6, 0xFB));
    SetBkColor(dc, RGB(0x16, 0x1C, 0x25));
    return reinterpret_cast<LRESULT>(a.field_brush);
  }

  case WM_COMMAND:
    if (HIWORD(wp) == EN_CHANGE && LOWORD(wp) == ID_EDIT_SEARCH) {
      a.filter = text_of(a.search);
      a.scroll_target = 0.0f;
      rebuild_visible(a);
      wake(a);
      return 0;
    }
    break;

  case WM_NCHITTEST:
    return hit_frame(a, POINT{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});

  case WM_NCMOUSEMOVE:
    if (wp == HTMAXBUTTON) {
      a.hot = W_MAXIMIZE;
      a.hover[W_MAXIMIZE];
      TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE | TME_NONCLIENT, w, 0};
      TrackMouseEvent(&track);
      wake(a);
      return 0;
    }
    break;

  case WM_NCMOUSELEAVE:
    if (a.hot == W_MAXIMIZE) {
      a.hot = W_NONE;
      wake(a);
    }
    break;

  case WM_NCLBUTTONDOWN:
    if (wp == HTMAXBUTTON) {
      a.pressed = W_MAXIMIZE;
      wake(a);
      return 0;
    }
    break;

  case WM_NCLBUTTONUP:
    if (wp == HTMAXBUTTON) {
      a.pressed = W_NONE;
      activate(a, W_MAXIMIZE);
      wake(a);
      return 0;
    }
    break;

  case WM_SIZE:
    a.render.resize(LOWORD(lp), HIWORD(lp));
    a.layout_dirty = true;
    build_layout(a);
    a.layout_dirty = false;
    position_panel_controls(a);
    position_search(a);
    wake(a);
    return 0;

  case WM_GETMINMAXINFO: {
    auto *info = reinterpret_cast<MINMAXINFO *>(lp);
    const int scale = static_cast<int>(a.dpi ? a.dpi : 96);
    info->ptMinTrackSize.x = MulDiv(980, scale, 96);
    info->ptMinTrackSize.y = MulDiv(640, scale, 96);
    return 0;
  }

  case WM_DPICHANGED: {
    a.dpi = HIWORD(wp);
    a.render.set_dpi(a.dpi);
    if (a.font)
      DeleteObject(a.font);
    a.font = CreateFontW(-MulDiv(11, static_cast<int>(a.dpi), 72), 0, 0, 0,
                         FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                         CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    for (HWND control : {a.search, a.panel.name, a.panel.cpu, a.panel.ram,
                         a.panel.disk})
      if (control)
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(a.font), TRUE);
    const RECT *suggested = reinterpret_cast<RECT *>(lp);
    SetWindowPos(w, nullptr, suggested->left, suggested->top,
                 suggested->right - suggested->left,
                 suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
    a.layout_dirty = true;
    wake(a);
    return 0;
  }

  case WM_PAINT: {
    PAINTSTRUCT ps{};
    BeginPaint(w, &ps);
    render(a);
    EndPaint(w, &ps);
    return 0;
  }

  case WM_TIMER:
    if (wp == TIMER_CHIME) {
      KillTimer(w, TIMER_CHIME);
      play_chime(false);
      return 0;
    }
    if (wp == TIMER_EXIT) {
      KillTimer(w, TIMER_EXIT);
      DestroyWindow(w);
      return 0;
    }
    if (wp == TIMER_FRAME) {
      LARGE_INTEGER now{};
      QueryPerformanceCounter(&now);
      float dt = a.frequency.QuadPart
                     ? static_cast<float>(now.QuadPart - a.previous.QuadPart) /
                           static_cast<float>(a.frequency.QuadPart)
                     : 0.016f;
      a.previous = now;
      dt = std::clamp(dt, 0.001f, 0.1f);
      if (tick(a, dt))
        InvalidateRect(w, nullptr, FALSE);
      else {
        KillTimer(w, TIMER_FRAME);
        a.timer_on = false;
      }
      return 0;
    }
    break;

  case WM_MOUSEMOVE: {
    const float x = to_dip(a, GET_X_LPARAM(lp));
    const float y = to_dip(a, GET_Y_LPARAM(lp));
    ensure_layout(a);
    const int previous = a.hot;
    a.hot = hit_test(a, x, y);
    if (a.hot != W_NONE)
      a.hover[a.hot];
    if (previous != a.hot) {
      a.keyboard = false;
      if (previous >= W_CARD || a.hot >= W_CARD)
        a.layout_dirty = true;
      TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, w, 0};
      TrackMouseEvent(&track);
      wake(a);
    }
    return 0;
  }

  case WM_MOUSELEAVE:
    a.hot = W_NONE;
    a.layout_dirty = true;
    wake(a);
    return 0;

  case WM_LBUTTONDOWN: {
    SetFocus(w);
    ensure_layout(a);
    const int id =
        hit_test(a, to_dip(a, GET_X_LPARAM(lp)), to_dip(a, GET_Y_LPARAM(lp)));
    a.pressed = id;
    a.focused = id;
    a.keyboard = false;
    if (id != W_NONE)
      SetCapture(w);
    wake(a);
    return 0;
  }

  case WM_LBUTTONUP: {
    const int id =
        hit_test(a, to_dip(a, GET_X_LPARAM(lp)), to_dip(a, GET_Y_LPARAM(lp)));
    ReleaseCapture();
    if (a.pressed != W_NONE && a.pressed == id)
      activate(a, id);
    a.pressed = W_NONE;
    a.layout_dirty = true;
    wake(a);
    return 0;
  }

  case WM_LBUTTONDBLCLK: {
    ensure_layout(a);
    const int id =
        hit_test(a, to_dip(a, GET_X_LPARAM(lp)), to_dip(a, GET_Y_LPARAM(lp)));
    if (id >= W_CARD && id < W_CARD_EDIT) {
      a.selected = id - W_CARD;
      launch(a);
    }
    wake(a);
    return 0;
  }

  case WM_MOUSEWHEEL:
    if (a.scroll_max > 0.0f && a.panel.kind == PanelKind::None) {
      a.scroll_target = std::clamp(
          a.scroll_target - static_cast<float>(GET_WHEEL_DELTA_WPARAM(wp)) * 0.6f,
          0.0f, a.scroll_max);
      wake(a);
    }
    return 0;

  case WM_KEYDOWN:
    on_key(a, wp);
    wake(a);
    return 0;

  case WM_DROPFILES:
    drop_files(a, reinterpret_cast<HDROP>(wp));
    wake(a);
    return 0;

  case WM_ERASEBKGND:
    return 1;

  case WM_JOB_STEP: {
    std::unique_ptr<std::wstring> text(reinterpret_cast<std::wstring *>(lp));
    a.step = *text;
    wake(a);
    return 0;
  }

  case WM_JOB_DONE: {
    std::unique_ptr<std::wstring> text(reinterpret_cast<std::wstring *>(lp));
    a.busy.store(false);
    const Job finished = a.job;
    a.job = Job::None;
    if (finished == Job::Install)
      a.engines = detect_all();
    if (finished == Job::Download && !a.pending_iso.empty()) {
      a.panel.iso = a.pending_iso;
      a.pending_iso.clear();
    }
    reload(a);
    notify(a, *text, wp == 0);
    a.layout_dirty = true;
    wake(a);
    return 0;
  }

  case WM_CLOSE:
    if (a.busy.load()) {
      notify(a, tr(S_ToastBusy), true);
      wake(a);
      return 0;
    }
    if (!a.closing) {
      a.closing = true;
      KillTimer(w, TIMER_CHIME);
      play_chime(true);
      close_panel(a);
      ShowWindow(w, SW_HIDE);
      SetTimer(w, TIMER_EXIT, CHIME_TAIL_MS, nullptr);
    }
    return 0;

  case WM_DESTROY:
    KillTimer(w, TIMER_CHIME);
    KillTimer(w, TIMER_EXIT);
    if (a.timer_on)
      KillTimer(w, TIMER_FRAME);
    a.render.destroy();
    if (a.font)
      DeleteObject(a.font);
    if (a.field_brush)
      DeleteObject(a.field_brush);
    PostQuitMessage(0);
    return 0;

  default:
    break;
  }
  return DefWindowProcW(w, message, wp, lp);
}

void enable_dpi_awareness() {
  using SetContext = BOOL(WINAPI *)(DPI_AWARENESS_CONTEXT);
  if (HMODULE user32 = GetModuleHandleW(L"user32.dll"))
    if (auto set = reinterpret_cast<SetContext>(
            GetProcAddress(user32, "SetProcessDpiAwarenessContext")))
      set(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
}

} // namespace

int run_gui(Store &store) {
  HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\DragonVMTools.Gui.1");
  const bool owned = mutex && GetLastError() != ERROR_ALREADY_EXISTS;
  if (!owned) {
    if (HWND existing = FindWindowW(L"DragonVMToolsWindow", nullptr)) {
      ShowWindow(existing, SW_RESTORE);
      SetForegroundWindow(existing);
    }
    if (mutex)
      CloseHandle(mutex);
    return 0;
  }
  enable_dpi_awareness();
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  set_language(store.load_settings().language);

  App app;
  app.store = &store;
  if (!app.render.create_device_independent()) {
    MessageBoxW(nullptr, tr(S_ErrDirect2D),
                L"Dragon VM Tools", MB_ICONERROR);
    ReleaseMutex(mutex);
    CloseHandle(mutex);
    return 5;
  }

  WNDCLASSEXW wc{sizeof(wc)};
  wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
  wc.lpfnWndProc = window_proc;
  wc.hInstance = GetModuleHandleW(nullptr);
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = L"DragonVMToolsWindow";
  wc.hbrBackground = nullptr;
  wc.hIcon = static_cast<HICON>(LoadImageW(wc.hInstance, MAKEINTRESOURCEW(kAppIcon),
                                           IMAGE_ICON, 0, 0, LR_DEFAULTSIZE));
  wc.hIconSm = static_cast<HICON>(
      LoadImageW(wc.hInstance, MAKEINTRESOURCEW(kAppIcon), IMAGE_ICON,
                 GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
  if (!wc.hIcon)
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
  RegisterClassExW(&wc);

  const int dpi = static_cast<int>(GetDpiForSystem());
  HWND window = CreateWindowExW(0, wc.lpszClassName, L"Dragon VM Tools",
                                WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                CW_USEDEFAULT, CW_USEDEFAULT, MulDiv(1180, dpi, 96),
                                MulDiv(780, dpi, 96), nullptr, nullptr, wc.hInstance,
                                &app);
  if (!window) {
    app.render.destroy();
    CoUninitialize();
    ReleaseMutex(mutex);
    CloseHandle(mutex);
    return 5;
  }
  ShowWindow(window, SW_SHOW);
  UpdateWindow(window);

  MSG msg{};
  while (GetMessageW(&msg, nullptr, 0, 0)) {
    if (IsDialogMessageW(window, &msg))
      continue;
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  CoUninitialize();
  ReleaseMutex(mutex);
  CloseHandle(mutex);
  return static_cast<int>(msg.wParam);
}

} // namespace dvm
