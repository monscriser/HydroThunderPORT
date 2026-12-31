// The boats of the kit through the builder: mod_build_test <Base.apf> <out folder> <glb with its mod.json beside it>...
// Checks every file by reading it back and writes a picture of each boat, closed and open.
#include <chrono>
#include <cstdio>
#include <iterator>

#include "../../../app/src/ht_mod_build.h"
using namespace ht;
using model::Vec;
static std::vector<uint8_t> Load(const std::string& p) { std::ifstream in(p, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
int main(int argc, char** argv) {
  pack::Files().Open(argv[1], "");
  int bad = 0;
  const auto check = [&](bool ok, const std::string& what) { if (!ok) { std::printf("  WRONG: %s\n", what.c_str()); ++bad; } };
  for (int i = 3; i < argc; ++i) {
    const std::string path = argv[i], base = path.substr(0, path.rfind('/'));
    std::string error;
    const auto start = std::chrono::steady_clock::now();
    const auto scene = glb::Read(Load(path), [](auto) { return std::optional(texture::Image(4, 4, {200, 200, 200, 255})); }, error);
    const auto text = Load(base + "/mod.json");
    const auto j = json::Read({reinterpret_cast<const char*>(text.data()), text.size()});
    if (!scene) { std::printf("%s: %s\n", path.c_str(), error.c_str()); ++bad; continue; }
    if (std::getenv("HT_BLIND")) for (auto& n : const_cast<glb::Scene&>(*scene).nodes) if (n.name.starts_with("FX_")) n.name = "Empty";  // only the shape is left
    mods::Plan plan;
    plan.id = "test." + path.substr(path.rfind('/') + 1);
    if (j && !std::getenv("HT_BARE")) {
      plan.id = (*j)["id"].Text(); plan.sure = true;
      for (const auto& n : (*j)["turbo"]["boostNodes"].list) plan.boost.push_back(n.Text());
      for (const auto& n : (*j)["wakeNodes"].list) plan.wake.push_back(n.Text());
      plan.paint = {(*j)["paintSlots"]["primary"].Text(), (*j)["paintSlots"]["secondary"].Text(), (*j)["paintSlots"]["accent"].Text()};
    }
    const auto built = mods::Build(*scene, plan, pack::Files(), "test", error);
    if (!built) { std::printf("%s: %s\n", path.c_str(), error.c_str()); ++bad; continue; }
    const auto& r = built->report;
    std::printf("%s: %s, %.2f x %.2f x %.2f, %zu triangles -> %zu (%zu vertices) / %zu / %zu, %d bones, %lld ms\n", mods::BoatId(plan.id).c_str(), r.shape.c_str(), r.high.x - r.low.x, r.high.y - r.low.y, r.high.z - r.low.z, r.triangles, r.drawn,
                r.vertices, r.second, r.third, r.bones, static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count()));
    for (const auto& n : r.jets) std::printf("  jet %s %.2f %.2f %.2f size %.2f\n", n.node.c_str(), n.at.x, n.at.y, n.at.z, n.size);
    for (const auto& n : r.notes) std::printf("  note %s\n", n.c_str());
    size_t bytes = 0;
    for (const auto& f : built->files) {
      bytes += f.bytes.size();
      if (f.type == "AkCollisionMeshAsset" || f.type == "AkFluidsMeshAsset") {
        const auto m = f.type[2] == 'C' ? shape::ReadCollision(f.bytes) : shape::ReadFluid(f.bytes);
        check(m && m->Volume() > 0.01f, f.name + " solid");
        if (m && f.name.ends_with("/c")) { const auto [l, h] = m->Box(); std::printf("  hits: %zu faces, %.2f %.2f %.2f / %.2f %.2f %.2f, volume %.1f\n", m->faces.size(), l.x, l.y, l.z, h.x, h.y, h.z, m->Volume()); }
        if (m) { std::map<std::pair<uint32_t, uint32_t>, int> sides; for (const auto& q : m->faces) for (int k = 0; k < 3; ++k) ++sides[{q[k], q[(k + 1) % 3]}]; bool closed = true; for (const auto& [s, n] : sides) closed &= n == 1 && sides.count({s.second, s.first}); check(closed, f.name + " closed"); }
      } else if (f.type.ends_with("ModelAsset")) {
        const auto m = model::Model::Read(f.bytes, f.type == "AkAnimatedModelAsset");
        check(m && m->parts.size() == 1 && m->parts[0].triangles == m->indices.size() / 3 && m->parts[0].last_vertex + 1 == m->vertices.size(), f.name + " model");
        // The pieces of the wreck end where it breaks: nothing sticks out.
        if (m && (f.name.ends_with("/w1") || f.name.ends_with("/w2"))) {
          float past = 0;
          for (const auto& v : m->vertices) past = std::max({past, v.at.y - (r.low.y + r.high.y) / 2, 0.21f * (r.high.x - r.low.x) - std::fabs(v.at.x)});
          check(past < 0.01f, f.name + " sticks out by " + std::to_string(past));
        }
      } else if (f.type == "AkTextureAsset") check(texture::Read(f.bytes).has_value(), f.name + " texture");
    }
    std::printf("  %zu files, %.1f MB\n", built->files.size(), bytes / 1048576.0);
    // Only effects that start where they are put; what the owner chose is in the bars and in the numbers, and never more than fair.
    auto made = built->body;
    if (auto* p = made.Find("Pfx")) for (auto& [key, list] : p->map) if (list.kind == akjb::Value::kList) for (auto& e : list.list)
      if (const auto* what = e.kind == akjb::Value::kMap ? e.Find("Effect") : nullptr) check(mods::detail::Placed(what->text), key + " " + what->text);
    if (i == 3) {
      const auto number = [](const akjb::Value* v) { return !v ? -1.0f : v->kind == akjb::Value::kFloat ? std::bit_cast<float>(uint32_t(v->bits)) : float(int32_t(v->bits)); };
      const auto with = [&](std::array<int, 5> specs) { auto other = plan; other.specs = specs; auto b = mods::Build(*scene, other, pack::Files(), "test", error); return std::move(b->body); };
      auto fast = with({10, 5, 5, 5, 5}), greedy = with({10, 10, 10, 10, 10}), slow = with({1, 8, 8, 8, 5});
      check(number(fast.At({"Engine", "Max Forward Speed"})) == 160 && number(slow.At({"Engine", "Max Forward Speed"})) == 131, "speed chosen");
      check(number(slow.At({"Engine", "Max Thrust"})) > number(fast.At({"Engine", "Max Thrust"})), "thrust chosen");
      check(number(slow.At({"Hull", "Fast Steering Speed"})) > number(fast.At({"Hull", "Fast Steering Speed"})), "handling chosen");
      check(number(fast.At({"Stats", "TopSpeed"})) == 10 && number(greedy.At({"Stats", "TopSpeed"})) == 6 && number(greedy.At({"Stats", "AirControl"})) == 6, "bars");
      check(mods::Fair({0, 0, 0, 0, 0})[0] == 0 && mods::Fair({99, -5, 1, 1, 1}) == std::array<int, 5>{10, 1, 1, 1, 1}, "limits");
    }
    // Closed, open by its animation, and the two simpler ones.
    const int w = 420, h = 260;
    texture::Image page(w * 3, h * 2, {40, 60, 90, 255});
    const auto put = [&](const render::Shot& s, int x0, int y0) { for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) if (const auto& p = s.image.At(x, y); p.a > 127) page.At(x0 * w + x, y0 * h + y) = p; };
    render::Scene closed{&built->shape, &built->sheet, {}, {}}, open = closed;
    for (const auto& f : built->files) if (f.type == "AkAnimationAsset" && f.name.ends_with("/x")) {
      const auto word = [&](size_t at) { return model::Get(f.bytes.data() + at); };
      const uint32_t bones = word(0), frames = word(4);
      check(f.bytes.size() == 8 + 32 + 1 + size_t(bones) * frames * 48 && bones == built->shape.bones.size(), "animation");
      std::vector<glb::Matrix> at(bones), move(bones);
      std::vector<glb::Joint> joint(bones);
      float drift = 0;
      const auto rest = [&](uint32_t b) { auto pose = built->shape.bones[b].pose; pose.turn = {-pose.turn.x, -pose.turn.y, -pose.turn.z, pose.turn.w}; return pose; };  // the game turns the other way
      for (const uint32_t frame : {0u, frames - 1}) {
        for (uint32_t b = 0; b < bones; ++b) {
          const uint8_t* p = f.bytes.data() + 8 + (size_t(frame) * bones + b) * 48;
          const auto g = [&](int k) { return model::GetFloat(p + k * 4); };
          const int parent = built->shape.bones[b].parent;
          joint[b] = glb::Joined(parent < 0 ? nullptr : &joint[size_t(parent)], {{g(0), g(1), g(2)}, {-g(4), -g(5), -g(6), g(7)}, {g(8), g(9), g(10)}});
          at[b] = joint[b].all;
          move[b] = at[b] * glb::Inverse(glb::ToMatrix(rest(b)));
        }
        // Each piece where the file has it, and as big.
        const auto want = scene->Pose(scene->ClipOf("Turbo_On"), frame ? 99.0f : 0.0f);
        for (uint32_t b = 1; b < bones && plan.sure; ++b) if (const int n = b < built->carriers.size() && !built->carriers[b].empty() ? scene->Find(built->carriers[b]) : -1; n >= 0) {
          const float size = std::cbrt(std::fabs(want[size_t(n)].Size())), is = std::cbrt(std::fabs(at[b].Size()));
          check(std::fabs(size - is) < 0.002f + size * 0.002f, "size of " + built->carriers[b] + ": " + std::to_string(is) + ", not " + std::to_string(size));
        }
        if (!frame) for (const auto& v : built->shape.vertices) if (std::fabs(move[v.bone[0]].Size()) > 1e-3f) {  // what is closed to nothing is kept open
          const auto d = move[v.bone[0]].Point(v.at) - v.at; drift = std::max(drift, std::sqrt(model::Dot(d, d))); }
      }
      check(drift < 0.002f, "the first frame is not the rest: " + std::to_string(drift));
      for (const auto& v : built->shape.vertices) { open.moved.push_back(move[v.bone[0]].Point(v.at)); open.turned.push_back(model::Unit(move[v.bone[0]].Direction(v.normal))); }
      // Where the jets end up, against the marks of the file.
      const auto pose = scene->Pose(scene->ClipOf("Turbo_On"), 99);
      for (uint32_t b = 0; b < bones; ++b) if (built->shape.bones[b].name.starts_with("Jet")) {
        const auto& jet = r.jets[size_t(std::atoi(built->shape.bones[b].name.c_str() + 3) - 1)];
        const auto t = pose[size_t(scene->Find(jet.node))].Point({}), way = pose[size_t(scene->Find(jet.node))].Direction({0, 0, -1});
        if (!plan.sure) continue;
        const Vec want{-t.x, t.z, t.y}, d = at[b].Point({}) - want, e = at[b].Direction({0, -1, 0}) - Vec{-way.x, way.z, way.y};
        check(model::Dot(d, d) < 1e-5f && model::Dot(e, e) < 1e-4f, "jet " + jet.node);
      }
    }
    // Opening, loop and closing follow one another without a jump, and the loop goes round.
    const auto motion = [&](const char* name) -> const std::vector<uint8_t>* { for (const auto& f : built->files) if (f.name == std::string("Rw/B/test/") + name && f.type == "AkAnimationAsset") return &f.bytes; return nullptr; };
    const auto *x = motion("x"), *l = motion("l"), *e = motion("f");
    check((scene->ClipOf("Turbo_Loop") != nullptr) == (l != nullptr) && (l != nullptr) == (r.loop > 0) && (!e || l), "loop");
    if (l) {
      const auto poses = [&](const std::vector<uint8_t>& f, uint32_t frame) {
        const uint32_t bones = model::Get(f.data());
        std::vector<model::Pose> all;
        for (uint32_t b = 0; b < bones; ++b) { const uint8_t* p = f.data() + 8 + (size_t(frame) * bones + b) * 48; const auto g = [&](int k) { return model::GetFloat(p + k * 4); }; all.push_back({{g(0), g(1), g(2)}, {g(4), g(5), g(6), g(7)}, {g(8), g(9), g(10)}}); }
        return all;
      };
      const auto step = [&](const std::vector<model::Pose>& a, const std::vector<model::Pose>& b, float& place, float& turn) {
        place = turn = 0;
        for (size_t i = 0; i < a.size(); ++i) {
          const Vec d = a[i].at - b[i].at, z = a[i].scale - b[i].scale;
          place = std::max({place, std::sqrt(model::Dot(d, d)), std::sqrt(model::Dot(z, z))});
          if (std::min(a[i].scale.x, b[i].scale.x) > 0.01f) turn = std::max(turn, 114.6f * std::acos(std::min(1.0f, std::fabs(a[i].turn.x * b[i].turn.x + a[i].turn.y * b[i].turn.y + a[i].turn.z * b[i].turn.z + a[i].turn.w * b[i].turn.w))));
        }
      };
      const auto last = [&](const std::vector<uint8_t>& f) { return poses(f, model::Get(f.data() + 4) - 1); };
      float place, turn, most = 0, spin = 0;
      for (uint32_t k = 1; k < model::Get(l->data() + 4); ++k) { step(poses(*l, k - 1), poses(*l, k), place, turn); most = std::max(most, place); spin = std::max(spin, turn); }
      const auto seam = [&](const char* what, const std::vector<model::Pose>& a, const std::vector<model::Pose>& b, float room) { step(a, b, place, turn); std::printf("  %s: %.4f m, %.2f degrees\n", what, place, turn); check(place <= most + 0.002f && turn <= room, what); };
      std::printf("  loop: %u frames, %.2f s, at most %.4f m and %.2f degrees a frame\n", model::Get(l->data() + 4), r.loop, most, spin);
      seam("opening to loop", last(*x), poses(*l, 0), 0.5f); seam("loop round", last(*l), poses(*l, 0), spin * 1.1f + 0.5f);
      if (e) seam("closing to rest", last(*e), poses(*x, 0), 0.5f);
    }
    put(render::Draw(closed, {{7, 9, 4}}, w, h), 0, 0); put(render::Draw(open, {{4, -9, 4}}, w, h), 1, 0); put(render::Draw(closed, {{4, -9, 4}}, w, h), 2, 0);
    for (const auto& f : built->files) {
      const bool one = f.name == "Rw/B/test/1", two = f.name == "Rw/B/test/2";
      if ((!one && !two) || !f.type.ends_with("ModelAsset")) continue;
      const auto m = model::Model::Read(f.bytes, one);
      put(render::Draw({&*m, &built->sheet, {}, {}}, {{7, 9, 4}}, w, h), one ? 0 : 1, 1);
    }
    const auto small = texture::Half(texture::Half(texture::Half(built->sheet)));
    for (int y = 0; y < 256; ++y) for (int x = 0; x < 256; ++x) page.At(w * 2 + 80 + x, h + 2 + y) = small.At(x, y);
    std::ofstream ppm(std::string(argv[2]) + "/" + mods::BoatId(plan.id) + (plan.sure ? "" : "_bare") + ".ppm", std::ios::binary);
    ppm << "P6\n" << page.width << ' ' << page.height << "\n255\n";
    for (const auto& p : page.pixels) ppm.put(char(p.r)).put(char(p.g)).put(char(p.b));
  }
  std::printf(bad ? "%d WRONG\n" : "all right\n", bad);
  return bad != 0;
}
