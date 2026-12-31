#include "sdk_cvars.h"

#include <initializer_list>
#include <string_view>

namespace {
struct ForwardedStringRegistration {
  constexpr native_x_renderer::sdk::IgnoredRegistration allowed(std::initializer_list<std::string_view>) const {
    return {};
  }
};
}  // namespace

#undef REXCVAR_DEFINE_STRING
#define REXCVAR_DEFINE_STRING(name, default_value, category, description)                 \
  std::string& FLAGS_##name##_storage_() {                                               \
    thread_local native_x_renderer::sdk::Forwarded<std::string> forwarded;                \
    return forwarded.Get(#name, default_value);                                          \
  }                                                                                     \
  [[maybe_unused]] static constexpr auto native_x_renderer_cvar_##name =                  \
      ForwardedStringRegistration{}

#include NATIVE_X_RENDERER_SDK_SPIRV_CPP
