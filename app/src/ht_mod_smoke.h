#pragma once
// The smoke of the exhausts of a mod (extras.htpExhaust): a particle effect of our own, in the words of the game's. The game starts
// it with the nitro and ends it with it, as the fire of the jets: first a dark puff, then small ones while it blows.
// It goes along with the boat and its middle stays clear: it is blown outwards, and it is gone before it gets to the camera.
#include "ht_akjb.h"

namespace ht::smoke {
inline constexpr const char* kName = "Generic/Boat/Boost/Htp_Diesel";

inline akjb::Value System() {
  using akjb::Value;
  const auto node = [](const char* base, const char* type, Value properties) {
    auto v = Value::Map();
    v.Set("BaseType", Value::Text(base)); v.Set("Type", Value::Text(type)); v.Set("Properties", std::move(properties));
    return v;
  };
  const auto three = [](float x, float y, float z) { auto v = Value::Map(); v.Set("X", Value::Float(x)); v.Set("Y", Value::Float(y)); v.Set("Z", Value::Float(z)); return v; };
  const auto colour = [](int c, int a) { auto v = Value::Map(); v.Set("A", Value::Int(a)); v.Set("B", Value::Int(c)); v.Set("G", Value::Int(c)); v.Set("R", Value::Int(c)); return v; };
  // y of the effect is against the way out of the pipe, z is up. `many` puffs at `rate` a second from `delay` on; 0: for as long as it blows.
  // Up and nearly black: lower or grey it is lost in the water the boat throws. ("Pfx/SoftCloud" mixed this way is not seen at all.)
  const auto puffs = [&](float delay, int many, int rate, float size, int alpha, float life, float fade) {
    auto p = Value::Map(), e = Value::Map(), a = Value::Map(), d = Value::Map(), g = Value::Map(), children = Value::Map();
    p.Set("Blend Mode", Value::Text("Modulate")); p.Set("Clip Threshold", Value::Float(0.15f)); p.Set("Near Fade Max", Value::Int(3)); p.Set("Near Fade Min", Value::Float(1.5f));
    p.Set("Space", Value::Text("Object")); if (delay > 0) p.Set("Start Delay", Value::Float(delay));
    p.Set("Texture Asset", Value::Text("Pfx/SoftCloud_thickmiddle")); p.Set("Tile Texture Asset", Value::Text("Pfx/fire03_white"));
    e.Set("Max Angular Velocity", Value::Int(60)); e.Set("Max Color", colour(42, alpha)); e.Set("Max Lifespan", Value::Float(life)); e.Set("Max Linear Velocity", three(0.6f, -3.5f, 4.2f));
    e.Set("Max Position", three(0.03f, 0, 0.03f)); e.Set("Max Rotation", Value::Int(360)); e.Set("Max Scale", Value::Float(size)); if (many) e.Set("Max Spawn Count", Value::Int(many));
    e.Set("Min Angular Velocity", Value::Int(-60)); e.Set("Min Color", colour(10, alpha * 3 / 4)); e.Set("Min Lifespan", Value::Float(life * 0.65f)); e.Set("Min Linear Velocity", three(-0.6f, -6, 2.2f));
    e.Set("Min Position", three(-0.03f, -0.1f, -0.03f)); e.Set("Min Scale", Value::Float(size * 0.7f)); e.Set("Min Tile Offset U", Value::Int(-1)); e.Set("Min Tile Offset V", Value::Int(-1));
    e.Set("Spawn Per Second", Value::Int(rate));
    a.Set("Rate", Value::Float(fade)); a.Set("Start Delay", Value::Float(0.1f));
    d.Set("Amount", Value::Int(2)); d.Set("Start Delay", Value::Float(0.1f));
    g.Set("Rate", Value::Int(120));
    children.Set("Emit", node("process", "AkPfxEmitQuadFountain", std::move(e)));
    children.Set("Fade", node("process", "AkPfxTickAlpha", std::move(a)));
    children.Set("Grow", node("process", "AkPfxTickScale", std::move(g)));
    children.Set("Slow", node("process", "AkPfxTickDampenVelocity", std::move(d)));
    auto v = node("pattern", "AkPfxQuadPattern", std::move(p));
    v.Set("ChildNodes", std::move(children));
    return v;
  };
  auto parts = Value::Map();
  parts.Set("Burst", puffs(0, 11, 32, 0.6f, 225, 0.85f, -1.2f));
  parts.Set("Pulse", puffs(0.35f, 0, 7, 0.42f, 190, 0.65f, -1.6f));
  auto system = node("system", "AkPfxSystem", Value::Map());
  system.Set("ChildNodes", std::move(parts));
  return system;
}
// The effects of the game all tracks share: ours goes in with the others of the nitro.
inline bool Put(akjb::Value& tree) {
  auto* list = tree.At({"ChildNodes", "Boat", "ChildNodes", "Boost", "ChildNodes"});
  if (!list || list->kind != akjb::Value::kMap || !list->Find("Razorback_Rocket_Fire")) return false;
  list->Set("Htp_Diesel", System());
  return true;
}
}  // namespace ht::smoke
