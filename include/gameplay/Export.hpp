#pragma once

/// Imports the public Gameplay+ classes and functions from the loaded mod.
#if defined(_WIN32)
#if defined(GAMEPLAY_BUILD)
#define GAMEPLAY_API __declspec(dllexport)
#else
#define GAMEPLAY_API __declspec(dllimport)
#endif
#else
#define GAMEPLAY_API __attribute__((visibility("default")))
#endif
