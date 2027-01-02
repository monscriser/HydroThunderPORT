// Build identity, in its own header so anything can show it.
//
// These used to live in ht_app_common.h, which pulls in the whole ReXApp
// framework and spdlog - far too much to include just to print a version
// string in the settings panel. Splitting them out keeps ONE source of truth:
// ht_app_common.h includes this rather than defining its own copy, so the
// panel and the app can never disagree about what build this is.

#pragma once

// Internal short name. This also becomes the config filename and the log
// prefix, so it must stay a valid Windows filename - no colons, no spaces.
#define HT_BUILD_TITLE "htrecomp"
// Compared by the updater and sent back on the first start of a new version.
#ifndef HT_BUILD_VERSION
#define HT_BUILD_VERSION "2.2.1"
#endif
#define HT_BUILD_NUMBERS 2,2,1,0  // the same, for the properties of the Windows programs
// The commit, given by the build. Shown with the version and checked by tools/wsl/package_200.py.
#ifndef HT_BUILD_ID
#define HT_BUILD_ID "dev"
#endif
#define HT_BUILD_STAMP HT_BUILD_VERSION "-" HT_BUILD_ID
// Shown in the launcher's top bar.
#if defined(HT_DIAG_BUILD) && HT_DIAG_BUILD
#define HT_BUILD_CHANNEL "MEDI\xC3\x87\xC3\x83O"
#else
#define HT_BUILD_CHANNEL "BUILD DEV"
#endif

// The name shown on the window. Set explicitly in main.cpp rather than by
// renaming the app, precisely because this one is NOT a legal filename.
#define HT_WINDOW_TITLE "HydroThunderPORT Reworked"
