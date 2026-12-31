#pragma once
// The script of a track starts the animations of its props by the place of the boat. The spaceship of Area 51 comes down in 4.3 s and
// hovers from the next place on: a boat faster than the script expects gets there earlier, and the ship jumped to the hover in the
// middle of its way. In Reworked, one that repeats comes in while the one before finishes, by the game's own blend between two. And
// the script asks again for each boat that goes by: what is still under way, or already led to the one that repeats, is not begun anew.
#include <algorithm>
#include <cstdlib>
#include <map>

#include <rex/hook.h>
#include <rex/logging.h>

#include "hydrothunder_init.h"
#include "ht_aspect.h"
#include "ht_mode.h"

// "Play this animation": (out, prop, arguments: a type and a value each - the animation, the second it starts at, the seconds of the
// blend, its speed, whether it repeats, ...). The prop has its animations at +384 (list at +16, how many at +20): each has the file at
// +16 (its seconds at +28), whether it repeats at +20, its speed at +24 and where it is at +28.
REX_EXTERN(rex_original_sub_821C6FA0);
REX_HOOK_RAW(sub_821C6FA0) {
  const uint32_t arguments = ctx.r5.u32, player = REX_LOAD_U32(ctx.r4.u32 + 384), count = player ? REX_LOAD_U32(player + 20) : 0;
  // By prop: the last animation asked for and the last of those that do not repeat (their numbers, as the script gives them).
  struct Asked { uint32_t last = 0, once = 0; };
  static std::map<uint32_t, Asked> asked;
  if (const uint32_t prop = ctx.r4.u32; ht::mode::Reworked() && player && REX_LOAD_U32(arguments) == 6) {
    Asked& was = asked[prop];
    if (!count) was = {};  // a new race
    const uint32_t file = REX_LOAD_U32(arguments + 4);
    const bool repeats = REX_LOAD_U32(arguments + 32) == 3 && REX_LOAD_U8(arguments + 36);
    if (count) {
      const uint32_t now = REX_LOAD_U32(REX_LOAD_U32(player + 16) + (count - 1) * 4);
      const bool under_way = REX_LOAD_U8(now + 20) || ht::aspect::Read(base, now + 28) < ht::aspect::Read(base, REX_LOAD_U32(now + 16) + 28) - 0.02f;
      if (was.last == file ? under_way : !repeats && was.once == file && REX_LOAD_U8(now + 20)) {
        REXLOG_INFO("[ht-prop] {:08X} asked again for {:08X}: left as it is", prop, file);
        REX_STORE_U32(ctx.r3.u32, 0);  // what the function gives back
        return;
      }
    }
    was.last = file;
    if (!repeats) was.once = file;
  }
  float left = 0;
  if (ht::mode::Reworked() && count && REX_LOAD_U32(arguments + 16) == 2 && ht::aspect::Read(base, arguments + 20) == 0 &&
      REX_LOAD_U32(arguments + 32) == 3 && REX_LOAD_U8(arguments + 36)) {
    const uint32_t now = REX_LOAD_U32(REX_LOAD_U32(player + 16) + (count - 1) * 4);
    const float speed = ht::aspect::Read(base, now + 24);
    if (!REX_LOAD_U8(now + 20) && speed > 0) left = (ht::aspect::Read(base, REX_LOAD_U32(now + 16) + 28) - ht::aspect::Read(base, now + 28)) / speed;
  }
  const bool blend = left > 0.02f && left < 10;
  if (blend) ht::aspect::Write(base, arguments + 20, left);
  rex_original_sub_821C6FA0(ctx, base);
  if (!blend) return;
  ht::aspect::Write(base, arguments + 20, 0);  // the script gives the same ones again in the next race
  REXLOG_INFO("[ht-prop] an animation had {:.2f} s left: the next one comes in meanwhile", left);
}
