#include "strings.hpp"
#include <atomic>

namespace dvm {
namespace {

const wchar_t *const kFrench[S_Count] = {
#define DVM_FR(name, fr, en) fr,
    DVM_STRINGS(DVM_FR)
#undef DVM_FR
};

const wchar_t *const kEnglish[S_Count] = {
#define DVM_EN(name, fr, en) en,
    DVM_STRINGS(DVM_EN)
#undef DVM_EN
};

std::atomic<Language> g_language{Language::French};

} // namespace

void set_language(Language value) {
  g_language.store(value, std::memory_order_relaxed);
}

Language language() { return g_language.load(std::memory_order_relaxed); }

const wchar_t *tr(Str id) {
  if (id < 0 || id >= S_Count)
    return L"";
  return language() == Language::English ? kEnglish[id] : kFrench[id];
}

} // namespace dvm
