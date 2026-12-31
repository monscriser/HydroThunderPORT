#pragma once

// Optional integration-test input. Enabled only by HT_BOOT_TEST=1; normal
// launches keep the standard keyboard and controller drivers unchanged.
#include <array>
#include <atomic>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <string>
#include <thread>
#include <SDL3/SDL.h>
#include <sstream>
#include <rex/input/input_driver.h>
#include <rex/logging.h>

namespace rex::input {
struct HtBootTestPad {
  unsigned buttons = 0, trigger = 0;
  int lx = 0, ly = 0;
  bool disconnected = false;
};

// The game polls every player several times per frame. Opening the command file
// in those calls put file system stalls (antivirus, a half-written file) into
// the frame time, so one background thread reads it and the polls only load the
// last complete command.
class HtBootTestFile {
 public:
  static HtBootTestFile& Get() {
    static HtBootTestFile file;
    return file;
  }
  HtBootTestPad Pad(uint32_t user) {
    if (sync_) Read();
    const uint64_t value = pads_[user].load(std::memory_order_acquire);
    return {unsigned(value & 0xffff), unsigned((value >> 16) & 0xff),
            static_cast<int16_t>(value >> 32), static_cast<int16_t>(value >> 48), bool(value & (1ull << 24))};
  }

 private:
  using Clock = std::chrono::steady_clock;
  HtBootTestFile() {
    // Diagnostic control: HT_BOOT_TEST_SYNC=1 restores the reads inside the polls.
    const char* sync = std::getenv("HT_BOOT_TEST_SYNC");
    sync_ = sync && std::strcmp(sync, "1") == 0;
    REXLOG_WARN("[ht-boot-test] command file read {}", sync_ ? "inside the polls" : "by its own thread");
    Read();
    if (!sync_) {
      thread_ = std::thread([this] {
        while (!stop_.load(std::memory_order_relaxed)) {
          Read();
          ReadDesktopInput();
          std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
      });
    }
  }
  ~HtBootTestFile() {
    stop_ = true;
    if (thread_.joinable()) thread_.join();
  }
  void Read() {
    const auto start = Clock::now();
    std::array<HtBootTestPad, 4> pads;
    bool complete;
    {
      std::ifstream commands("ht_test_input.txt");
      // A write in progress shows an empty file: keep the previous command.
      complete = bool(commands >> pads[0].buttons >> pads[0].trigger);
      // Keep the original P1/P2 layout and append one group per extra controller.
      commands >> pads[1].buttons >> pads[1].trigger >> pads[0].lx >> pads[0].ly >> pads[1].lx >> pads[1].ly;
      for (int slot = 2; slot < 4; ++slot) {
        commands >> pads[slot].buttons >> pads[slot].trigger >> pads[slot].lx >> pads[slot].ly;
      }
    }
    const double ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    if (ms > 5.0) REXLOG_WARN("[ht-stall] command file read took {:.1f} ms (complete={})", ms, complete);
    if (!complete) return;
    for (size_t i = 0; i < pads.size(); ++i) {
      const auto axis = [](int v) { return uint64_t(uint16_t(std::clamp(v, -32768, 32767))); };
      // Test protocol: 65536 is outside the 16-bit button mask. Publish the
      // connection flag with the same atomic snapshot as the axes and buttons.
      pads_[i].store((uint64_t(pads[i].buttons == 65536) << 24) |
                     uint64_t(pads[i].buttons & 0xffff) | (uint64_t(pads[i].trigger & 0xff) << 16) |
                         (axis(pads[i].lx) << 32) | (axis(pads[i].ly) << 48),
                     std::memory_order_release);
    }
  }
  // Keyboard and mouse for a window on a private desktop, which never has the
  // focus the system requires to deliver them. ht_test_keys.txt holds one
  // numbered line: "7 key <SDL scancode>", "8 text <letters>", "9 click <x> <y>",
  // "10 wheel <notches>", up positive.
  void ReadDesktopInput() {
    std::ifstream commands("ht_test_keys.txt");
    std::string line, kind;
    int number = 0;
    if (!commands || !std::getline(commands, line) || commands.eof()) return;
    std::istringstream words(line);
    if (!(words >> number >> kind) || number == last_key_) return;
    last_key_ = number;
    int count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    const SDL_WindowID window = windows && count ? SDL_GetWindowID(windows[0]) : 0;
    SDL_free(windows);
    SDL_Event event{};
    int a = 0, b = 0;
    if (kind == "key" && words >> a) {
      event.type = SDL_EVENT_KEY_DOWN;
      event.key.windowID = window;
      const int held = a / 1000;  // 12026: scancode 26 held for 12 tenths of a second
      event.key.scancode = SDL_Scancode(a % 1000);
      event.key.down = true;
      SDL_PushEvent(&event);
      std::this_thread::sleep_for(std::chrono::milliseconds(held ? held * 100 : 90));
      event.type = SDL_EVENT_KEY_UP;
      event.key.down = false;
      SDL_PushEvent(&event);
    } else if (std::string name, value; kind == "set" && words >> name) {  // 11 set <setting>=<value>;<setting>=<value>
      std::istringstream all(name);
      while (std::getline(all, name, '=') && std::getline(all, value, ';')) {
        rex::cvar::SetFlagByName(name, value);
        REXLOG_INFO("[ht-test] set {}={}", name, value);  // tools/test/guard.py looks for it
      }
      REXLOG_INFO("[ht-boot-test] settings changed");
    } else if (kind == "text" && words >> texts_.emplace_back()) {
      event.type = SDL_EVENT_TEXT_INPUT;
      event.text.windowID = window;
      event.text.text = texts_.back().c_str();
      SDL_PushEvent(&event);
    } else if (kind == "wheel" && words >> a) {
      event.type = SDL_EVENT_MOUSE_WHEEL;
      event.wheel.windowID = window;
      event.wheel.y = float(a);
      event.wheel.integer_y = a;
      SDL_GetMouseState(&event.wheel.mouse_x, &event.wheel.mouse_y);
      if (clicked_) event.wheel.mouse_x = click_x_, event.wheel.mouse_y = click_y_;
      SDL_PushEvent(&event);
    } else if (float x = 400, y = 300, dx = 0, dy = 0; (kind == "drag" && words >> x >> y >> dx >> dy) || (kind == "click" && words >> a >> b && b >= 10000)) {
      if (kind == "click") dx = float(a - 1000), dy = float(b - 11000);  // from 400, 300
      const auto send = [&](uint32_t type, float to_x, float to_y) {
        event = {};
        event.type = type;
        if (type == SDL_EVENT_MOUSE_MOTION) {
          event.motion.windowID = window;
          event.motion.x = to_x; event.motion.y = to_y;
        } else {
          event.button.windowID = window;
          event.button.button = SDL_BUTTON_LEFT;
          event.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
          event.button.clicks = 1;
          event.button.x = to_x; event.button.y = to_y;
        }
        SDL_PushEvent(&event);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
      };
      send(SDL_EVENT_MOUSE_MOTION, x, y);
      send(SDL_EVENT_MOUSE_BUTTON_DOWN, x, y);
      for (int i = 1; i <= 10; ++i) send(SDL_EVENT_MOUSE_MOTION, x + dx * i / 10.0f, y + dy * i / 10.0f);
      send(SDL_EVENT_MOUSE_BUTTON_UP, x + dx, y + dy);
    } else if (words.clear(), words.str(line), words >> number >> kind, kind == "click" && words >> a >> b) {
      event.type = SDL_EVENT_MOUSE_MOTION;
      event.motion.windowID = window;
      clicked_ = true, click_x_ = float(a), click_y_ = float(b);
      event.motion.x = float(a);
      event.motion.y = float(b);
      SDL_PushEvent(&event);
      for (bool down : {true, false}) {
        std::this_thread::sleep_for(std::chrono::milliseconds(90));
        event = {};
        event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        event.button.windowID = window;
        event.button.button = SDL_BUTTON_LEFT;
        event.button.down = down;
        event.button.clicks = 1;
        event.button.x = float(a);
        event.button.y = float(b);
        SDL_PushEvent(&event);
      }
    }
    REXLOG_WARN("[ht-boot-test] desktop input: {}", line);
  }
  int last_key_ = 0;
  bool clicked_ = false;
  float click_x_ = 0, click_y_ = 0;
  std::deque<std::string> texts_;
  std::array<std::atomic<uint64_t>, 4> pads_{};
  std::atomic<bool> stop_{false};
  bool sync_ = false;
  std::thread thread_;
};

// The test pilot's stick and buttons (ht_boat_at.h), in place of the file's for player 1. 1 << 20: nobody.
inline std::atomic<int> g_test_pilot{1 << 20}, g_test_pilot_buttons{0}, g_test_pilot_gas{255};

class HtBootTestDriver final : public InputDriver {
 public:
  explicit HtBootTestDriver(uint32_t user = 0) : InputDriver(nullptr, 0), started_(Clock::now()), user_(user) {}
  X_STATUS Setup() override { return X_STATUS_SUCCESS; }
  void EnumerateDevices(std::vector<DeviceInfo>& out) override {
    const auto pad = ReadPad();
    if (disconnected_.exchange(pad.disconnected) != pad.disconnected) {
      REXLOG_WARN("[ht-boot-test] Player {} {}", user_ + 1,
                  pad.disconnected ? "disconnected" : "reconnected");
    }
    if (pad.disconnected) return;
    DeviceInfo info;
    info.id = device_id();
    info.name = "Hydro Thunder boot test";
    info.synthetic = true;
    info.synthetic_user_index = user_;
    out.push_back(info);
  }
  X_RESULT GetDeviceState(DeviceId id, X_INPUT_STATE* state) override {
    if (id != device_id()) return X_ERROR_DEVICE_NOT_CONNECTED;
    if (!state) return X_ERROR_INVALID_PARAMETER;
    std::memset(state, 0, sizeof(*state));
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - started_).count();
    state->packet_number = static_cast<uint32_t>(ms);
    const auto pad = ReadPad();
    if (pad.disconnected) return X_ERROR_DEVICE_NOT_CONNECTED;
    if (!is_active()) return X_ERROR_SUCCESS;  // untouched, as the real drivers say it
    state->gamepad.buttons = static_cast<uint16_t>(pad.buttons);
    state->gamepad.right_trigger = static_cast<uint8_t>(pad.trigger);
    state->gamepad.thumb_lx = static_cast<int16_t>(pad.lx);
    state->gamepad.thumb_ly = static_cast<int16_t>(pad.ly);
    if (const int steer = g_test_pilot; user_ == 0 && steer != 1 << 20 && pad.trigger) {
      state->gamepad.thumb_lx = static_cast<int16_t>(steer);
      state->gamepad.buttons = static_cast<uint16_t>(pad.buttons | g_test_pilot_buttons);
      state->gamepad.right_trigger = static_cast<uint8_t>(g_test_pilot_gas);
    }
    const int value = pad.buttons | (pad.trigger << 16);
    if (last_pulse_.exchange(value) != value) {
      REXLOG_WARN("[ht-boot-test] Player {} polled buttons={} RT={} at {} ms", user_ + 1, pad.buttons, pad.trigger, ms);
    }
    return X_ERROR_SUCCESS;
  }
  X_RESULT GetDeviceCapabilities(DeviceId id, uint32_t, X_INPUT_CAPABILITIES* caps) override {
    if (id != device_id()) return X_ERROR_DEVICE_NOT_CONNECTED;
    if (ReadPad().disconnected) return X_ERROR_DEVICE_NOT_CONNECTED;
    if (caps) {
      std::memset(caps, 0, sizeof(*caps));
      caps->type = 1;
      caps->sub_type = 1;
      caps->gamepad.buttons = 0xffff;
    }
    return X_ERROR_SUCCESS;
  }
  X_RESULT SetDeviceVibration(DeviceId id, X_INPUT_VIBRATION*) override {
    return id == device_id() && !ReadPad().disconnected ? X_ERROR_SUCCESS : X_ERROR_DEVICE_NOT_CONNECTED;
  }
  X_RESULT GetDeviceKeystroke(DeviceId id, uint32_t, X_INPUT_KEYSTROKE* out) override {
    if (id != device_id()) return X_ERROR_DEVICE_NOT_CONNECTED;
    if (!out) return X_ERROR_INVALID_PARAMETER;
    const auto pad = ReadPad();
    if (pad.disconnected) return X_ERROR_DEVICE_NOT_CONNECTED;
    const uint32_t current = pad.buttons | (pad.trigger > 30 ? 1u << 17 : 0);
    const uint32_t changed = current ^ last_keys_;
    constexpr uint16_t vk[18] = {0x5810,0x5811,0x5812,0x5813,0x5814,0x5815,
      0x5816,0x5817,0x5805,0x5804,0,0,0x5800,0x5801,0x5802,0x5803,0x5806,0x5807};
    for (unsigned bit = 0; bit < 18; ++bit) {
      if (!(changed & (1u << bit))) continue;
      last_keys_ ^= 1u << bit;
      if (!vk[bit]) continue;
      *out = {};
      out->virtual_key = vk[bit];
      out->flags = current & (1u << bit) ? X_INPUT_KEYSTROKE_KEYDOWN : X_INPUT_KEYSTROKE_KEYUP;
      REXLOG_WARN("[ht-boot-test] Player {} keystroke {} flags {}", user_+1, vk[bit], uint16_t(out->flags));
      return X_ERROR_SUCCESS;
    }
    return X_ERROR_EMPTY;
  }
 private:
  HtBootTestPad ReadPad() const { return HtBootTestFile::Get().Pad(user_); }

  using Clock = std::chrono::steady_clock;
  static constexpr DeviceId kId = static_cast<DeviceId>(0x4854534d);
  DeviceId device_id() const { return static_cast<DeviceId>(static_cast<uint64_t>(kId) + user_); }
  Clock::time_point started_;
  uint32_t user_;
  uint32_t last_keys_ = 0;
  std::atomic<bool> disconnected_{false};
  std::atomic<int> last_pulse_{-1};
};
}  // namespace rex::input
