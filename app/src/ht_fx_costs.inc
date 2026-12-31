    // GPU, percent of the frame without effects: Lake Powell start, 1920x1080, RTX 5060 Ti, each on and off in turn in
    // the same race (native_x_renderer_fx_cost), 26/12/2026. What several share is counted once,
    // in Cost: 6% for the track's own shaders, 1% for the last pass. The medium preset was measured at 15%
    // there, everything together at 44%; in Asgard, before the relief read its picture twice more, 17% and 43%.
    {"ht_fx_light", "materials", 2, {0, 1, 2}, {0, 1, 5}, {}},
    {"ht_fx_shadows", "shadows", 2, {0, 1, 2}, {0, 6, 6}, {}},
    {"ht_fx_occlusion", "occlusion", 3, {0, 1, 2, 3}, {0, 0, 1, 2}, {0, 1, 1, 1}},
    {"ht_fx_water", "water", 2, {0, 1, 2}, {0, 2, 11}, {}},
    {"ht_fx_caustics", "caustics", 2, {0, 50, 100}, {0, 0, 0}, {}},
    {"ht_fx_shore", "shore", 1, {0, 100}, {0, 0}, {}},
    {"ht_fx_fog", "fog", 2, {0, 50, 100}, {0, 0, 0}, {}},
    {"ht_fx_shafts", "shafts", 3, {0, 30, 60, 100}, {0, 3, 3, 3}, {0, 0.45f, 0.45f, 0.45f}},
    {"ht_fx_bloom", "bloom", 3, {0, 1, 2, 3}, {0, 1, 1, 2}, {0, 2.7f, 2.7f, 2.7f}},
    {"ht_fx_tone", "tone", 2, {0, 1, 2}, {0, 0, 0}, {}},
    {"ht_fx_exposure", "exposure", 1, {0, 1}, {0, 0}, {}},
    {"ht_fx_vignette", "vignette", 3, {0, 20, 40, 70}, {0, 0, 0, 0}, {}},
    {"ht_fx_motion", "motion", 3, {0, 30, 60, 100}, {0, 3, 3, 3}, {}},
    {"ht_fx_grain", "grain", 3, {0, 20, 40, 70}, {0, 0, 0, 0}, {}},
    {"ht_fx_aberration", "aberration", 3, {0, 20, 40, 70}, {0, 0, 0, 0}, {}},
