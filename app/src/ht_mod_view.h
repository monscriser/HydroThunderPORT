#pragma once
// The boat of a mod to be looked at and corrected in the launcher: turned, with its parts opening, on the water, with its
// jets marked. Drawn by the processor on a thread of its own; the window only shows the last picture.
#include <condition_variable>

#include "ht_mod_store.h"

namespace ht::mods {
struct Look3D {  // what the picture is of
  float yaw = 35, pitch = 18, away = 1;  // degrees; away: 1 fits the boat
  bool flat = false;                     // no perspective
  float open = 0;                        // 0 closed, 1 the turbo open
  float loop = 0, close = 0;             // seconds in the loop and in the closing of the file, and how much of each is seen
  float looping = 0, closing = 0;
  bool water = true, grid = true;
  int width = 640, height = 360;
  bool fine = true;                      // twice the points; false while it moves
  int skin = 0;                          // which one it wears
  bool operator==(const Look3D&) const = default;
};
struct Shown {
  texture::Image image;
  render::Camera camera;
  Look3D look;
  std::vector<Nozzle> jets;              // where they are in this picture
  unsigned turn = 0, plan = 0;
};
// A place on the boat under a point of the picture, as a jet that looks astern.
struct Touch { bool hit = false; Nozzle nozzle; };

class Bench {
 public:
  ~Bench() { Close(); }
  void Open(Store* store, const Item& item, const Plan& plan) {
    std::lock_guard guard(lock_);
    store_ = store; item_ = item; plan_ = plan; ++plan_turn_; error_.clear(); shown_ = {}; report_ = {}; ready_ = false;
    if (!worker_.joinable()) { stop_ = false; worker_ = std::thread([this] { Loop(); }); }
    wake_.notify_one();
  }
  void Close() {
    { std::lock_guard guard(lock_); stop_ = true; wake_.notify_one(); }
    if (worker_.joinable()) worker_.join();
    built_.reset();
  }
  void Set(const Plan& plan) { std::lock_guard guard(lock_); plan_ = plan; ++plan_turn_; wake_.notify_one(); }
  void Set(const Look3D& look) { std::lock_guard guard(lock_); if (look == look_) return; look_ = look; ++look_turn_; wake_.notify_one(); }
  // Where the player clicked, from 0 to 1. The answer comes in Touched.
  void Pick(float x, float y) { std::lock_guard guard(lock_); pick_ = {x, y}; picking_ = true; wake_.notify_one(); }
  std::optional<Touch> Touched() { std::lock_guard guard(lock_); return std::exchange(touch_, std::nullopt); }
  // The same place on the other side, carried by the part that is there.
  Nozzle Mirror(const Nozzle& n) {
    std::lock_guard guard(work_);
    Nozzle m = n;
    m.at.x = -m.at.x; m.way.x = -m.way.x;
    if (!built_ || n.node.empty()) return m;
    float best = 1e9f;
    int bone = 0;
    for (const auto& v : built_->shape.vertices) { const Vec d = v.at - m.at; if (const float q = model::Dot(d, d); q < best) { best = q; bone = v.bone[0]; } }
    m.node = Carrier(bone);
    return m;
  }
  std::vector<std::string> Carriers() { std::lock_guard guard(lock_); return carriers_; }  // the parts that move
  bool Behind() { std::lock_guard guard(lock_); return built_turn_ != plan_turn_ && error_.empty(); }
  std::string Error() { std::lock_guard guard(lock_); return error_; }
  std::vector<std::string> Looks() { std::lock_guard guard(lock_); return looks_; }  // the names of its skins, when it has more than one
  Report About() { std::lock_guard guard(lock_); return report_; }
  std::shared_ptr<const Shown> Now() { std::lock_guard guard(lock_); return shown_; }

 private:
  using Matrix = glb::Matrix;
  std::string Carrier(int bone) const {  // a jet's own bone has no node: what carries it, then
    for (int b = bone; b > 0 && size_t(b) < built_->carriers.size(); b = built_->shape.bones[size_t(b)].parent)
      if (!built_->carriers[size_t(b)].empty()) return built_->carriers[size_t(b)];
    return {};
  }
  void Loop() {
    unsigned plan_done = 0, look_done = 0;
    for (;;) {
      Plan plan;
      Item item;
      Look3D look;
      unsigned plan_turn, look_turn;
      std::optional<std::pair<float, float>> pick;
      {
        std::unique_lock guard(lock_);
        wake_.wait(guard, [&] { return stop_ || plan_done != plan_turn_ || look_done != look_turn_ || picking_; });
        if (stop_) return;
        plan = plan_; item = item_; look = look_; plan_turn = plan_turn_; look_turn = look_turn_;
        if (picking_) { pick = pick_; picking_ = false; }
      }
      std::lock_guard busy(work_);
      if (plan_done != plan_turn) {
        std::string error;
        auto built = store_->Try(item, plan, error);
        std::lock_guard guard(lock_);
        plan_done = plan_turn;
        if (plan_turn_ != plan_turn) continue;  // it changed meanwhile
        built_turn_ = plan_turn;
        built_ = std::move(built);
        error_ = built_ ? std::string() : error.empty() ? "glb-damaged" : error;
        ready_ = built_.has_value();
        if (built_) { report_ = built_->report; looks_ = built_->looks; carriers_.clear(); for (const auto& c : built_->carriers) if (!c.empty()) carriers_.push_back(c); motion_.clear(); for (const auto& f : built_->files) if (f.type == "AkAnimationAsset") motion_[f.name.substr(f.name.find('/', 5) + 1)] = f.bytes; }
      }
      look_done = look_turn;
      if (!built_) continue;
      Pose(look);
      auto picture = Paint(look);
      picture->plan = plan_turn;
      std::optional<Touch> touch;
      if (pick) touch = At(*picture, pick->first, pick->second);
      std::lock_guard guard(lock_);
      picture->turn = ++shown_turn_;
      shown_ = std::move(picture);
      if (touch) touch_ = touch;
    }
  }
  // What the skin on show has of its own.
  const Wear* Worn(int skin) const { const auto& all = built_->report.wears; return all.empty() ? nullptr : &all[size_t(std::clamp(skin, 0, int(all.size()) - 1))]; }
  const model::Model& Dressed(int skin) const { const auto* w = Worn(skin); return w && w->set && size_t(w->set) <= built_->shapes.size() ? built_->shapes[size_t(w->set) - 1] : built_->shape; }
  const texture::Image& Sheet(int skin) const { return skin > 0 && size_t(skin) <= built_->sheets.size() ? built_->sheets[size_t(skin) - 1] : built_->sheet; }
  // Each bone at that moment of the opening.
  void Pose(const Look3D& look) {
    const auto& m = Dressed(look.skin);
    const size_t bones = m.bones.size();
    rest_.assign(bones, {}); now_.assign(bones, {});
    const auto standard = [](model::Pose p) { p.turn = {-p.turn.x, -p.turn.y, -p.turn.z, p.turn.w}; return glb::ToMatrix(p); };
    for (size_t b = 0; b < bones; ++b) rest_[b] = now_[b] = standard(m.bones[b].pose);
    const auto* worn = Worn(look.skin);
    const float loops = worn ? worn->loop : built_->report.loop, closes = worn ? worn->close : built_->report.close;
    const std::string set = SetOf(worn ? worn->set : 0);
    std::vector<model::Pose> seen;
    const auto mix = [&](const std::vector<uint8_t>& file, float place, bool turns, float weight) {  // place: 0 to 1
      if (weight <= 0 || file.size() <= 8 || model::Get(file.data()) != bones) return;
      const uint32_t frames = model::Get(file.data() + 4);
      if (!frames || file.size() < 8 + size_t(frames) * bones * 48) return;
      const uint32_t f = turns ? uint32_t(place * float(frames)) % frames : uint32_t(std::lround(std::clamp(place, 0.0f, 1.0f) * float(frames - 1)));
      const bool first = seen.empty();
      if (first) seen.resize(bones);
      for (size_t b = 0; b < bones; ++b) {
        const uint8_t* p = file.data() + 8 + (size_t(f) * bones + b) * 48;
        float v[12];
        for (int k = 0; k < 12; ++k) v[k] = model::GetFloat(p + k * 4);
        const model::Pose pose{{v[0], v[1], v[2]}, {v[4], v[5], v[6], v[7]}, {v[8], v[9], v[10]}};
        seen[b] = first ? pose : glb::Mix(seen[b], pose, weight);
      }
    };
    mix(motion_[set + "x"], look.open, false, 1);
    if (loops > 0) mix(motion_[set + "l"], look.loop / loops, true, look.looping);
    if (closes > 0) mix(motion_[set + "f"], look.close / closes, false, look.closing);
    std::vector<glb::Joint> joint(seen.size());
    for (size_t b = 0; b < seen.size(); ++b) {
      auto pose = seen[b];
      pose.turn = {-pose.turn.x, -pose.turn.y, -pose.turn.z, pose.turn.w};
      const int parent = m.bones[b].parent;
      joint[b] = glb::Joined(parent >= 0 ? &joint[size_t(parent)] : nullptr, pose);
      now_[b] = joint[b].all;
    }
    moved_.resize(m.vertices.size()); turned_.resize(m.vertices.size());
    std::vector<Matrix> go(bones);
    for (size_t b = 0; b < bones; ++b) go[b] = now_[b] * glb::Inverse(rest_[b]);
    for (size_t i = 0; i < m.vertices.size(); ++i) {
      const auto& v = m.vertices[i];
      const auto& a = go[std::min(size_t(v.bone[0]), bones - 1)];
      moved_[i] = a.Point(v.at); turned_[i] = model::Unit(a.Direction(v.normal));
    }
  }
  std::shared_ptr<Shown> Paint(const Look3D& look) {
    auto out = std::make_shared<Shown>();
    out->look = look;
    const Vec low = built_->report.low, high = built_->report.high, middle = (low + high) * 0.5f;
    const float size = std::sqrt(model::Dot(high - low, high - low));
    const float yaw = look.yaw * 0.01745329f, pitch = std::clamp(look.pitch, -89.0f, 89.0f) * 0.01745329f;
    const Vec from{std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), std::sin(pitch)};
    auto& c = out->camera;
    c.fov = look.flat ? 3.0f : 30.0f;
    c.target = middle;
    const float wide = float(look.width) / float(look.height), fit = size * 0.5f / std::tan(c.fov * 0.5f * 0.01745329f) * std::max(1.0f, 1.25f / wide);
    c.eye = middle + from * (fit * std::clamp(look.away, 0.15f, 3.0f));
    render::Scene scene{&Dressed(look.skin), &Sheet(look.skin), moved_, turned_};
    shot_ = render::Draw(scene, c, look.width, look.height, look.fine ? 2 : 1);
    auto& image = shot_.image;
    const render::View view(c, look.width, look.height);
    const int step = look.fine ? 2 : 1;
    const float pixel = 1 / view.scale;
    texture::Rows(image.height, [&](int first, int end) {
      for (int y = first; y < end; ++y) for (int x = 0; x < image.width; ++x) {
        auto& p = image.At(x, y);
        float back[3] = {16 + 14.0f * y / image.height, 34 + 26.0f * y / image.height, 58 + 38.0f * y / image.height};
        const Vec ray = view.Ray(x + 0.5f, y + 0.5f);
        const float ahead = model::Dot(ray, view.ahead);
        const float boat = shot_.depth[size_t(y * step) * size_t(image.width * step) + size_t(x * step)] / ahead;  // how far along the ray
        const float a = p.a / 255.0f;
        float rgb[3] = {p.r * a + back[0] * (1 - a), p.g * a + back[1] * (1 - a), p.b * a + back[2] * (1 - a)};
        const float t = std::fabs(ray.z) > 1e-5f ? -view.eye.z / ray.z : -1;
        if (t > 0 && t < boat) {
          const Vec w = view.eye + ray * t;
          const float edge = 7 - std::max(std::fabs(w.x), std::fabs(w.y - middle.y));  // a square of 14 m
          if (edge > 0) {
            const float soft = std::min(1.0f, edge);
            const auto mix = [&](float r, float g, float b, float k) { k *= soft; rgb[0] += (r - rgb[0]) * k; rgb[1] += (g - rgb[1]) * k; rgb[2] += (b - rgb[2]) * k; };
            if (look.water) mix(20, 118, 170, 0.45f);
            if (look.grid) {
              const float near_x = std::fabs(w.x - std::round(w.x)), near_y = std::fabs(w.y - std::round(w.y)), line = std::max(0.012f, t * pixel * 0.7f / std::max(0.2f, std::fabs(ray.z)));
              if (near_x < line || near_y < line) mix(190, 226, 245, std::round(w.x) == 0 && near_x < line ? 0.75f : 0.35f);
            }
          }
        }
        p = {uint8_t(std::clamp(rgb[0], 0.0f, 255.0f)), uint8_t(std::clamp(rgb[1], 0.0f, 255.0f)), uint8_t(std::clamp(rgb[2], 0.0f, 255.0f)), 255};
      }
    });
    out->image = image;
    size_t first = built_->shape.bones.size() - built_->report.jets.size();
    for (size_t i = 0; i < built_->report.jets.size(); ++i) {
      auto n = built_->report.jets[i];
      const Matrix go = now_[first + i] * glb::Inverse(rest_[first + i]);
      n.at = go.Point(n.at); n.way = model::Unit(go.Direction(n.way));
      out->jets.push_back(n);
    }
    return out;
  }
  Touch At(const Shown& s, float x, float y) {
    Touch t;
    const int step = s.look.fine ? 2 : 1, w = s.look.width * step, h = s.look.height * step;
    const int px = std::clamp(int(x * w), 0, w - 1), py = std::clamp(int(y * h), 0, h - 1);
    const size_t k = size_t(py) * size_t(w) + size_t(px);
    if (k >= shot_.triangle.size() || shot_.triangle[k] < 0) return t;
    const render::View view(s.camera, w, h);
    const Vec ray = view.Ray(px + 0.5f, py + 0.5f), at = view.eye + ray * (shot_.depth[k] / model::Dot(ray, view.ahead));
    const int bone = Dressed(s.look.skin).vertices[Dressed(s.look.skin).indices[size_t(shot_.triangle[k]) * 3]].bone[0];
    const Matrix back = rest_[size_t(bone)] * glb::Inverse(now_[size_t(bone)]);
    t.hit = true;
    t.nozzle = {Carrier(bone), back.Point(at), model::Unit(back.Direction({0, -1, 0})), 0.2f};
    return t;
  }

  std::mutex lock_, work_;
  std::condition_variable wake_;
  std::thread worker_;
  bool stop_ = false, picking_ = false, ready_ = false;
  Store* store_ = nullptr;
  Item item_;
  Plan plan_;
  Look3D look_;
  unsigned plan_turn_ = 0, look_turn_ = 0, built_turn_ = 0, shown_turn_ = 0;
  std::pair<float, float> pick_{};
  std::optional<Touch> touch_;
  std::string error_;
  Report report_;
  std::vector<std::string> carriers_, looks_;
  std::shared_ptr<const Shown> shown_;
  // Of the thread that draws, or under work_.
  std::optional<Built> built_;
  std::map<std::string, std::vector<uint8_t>> motion_;  // "x" opening, "l" loop, "f" closing; "1/x"... of the skins with their own
  std::vector<Matrix> rest_, now_;
  std::vector<Vec> moved_, turned_;
  render::Shot shot_;
};
}  // namespace ht::mods
