#pragma once

#include <cstddef>

// The engine's path helpers operate in place on caller-owned buffers. The port keeps those contracts and replaces the
// CRT aliases the reference used (FUN_00ec7750 is strstr, FUN_00ec7690 is strchr, FUN_00eca7f4 is tolower) with the
// standard functions.
//
// Reference: src/gamebryo2.2/corelibs/nisystem/nipath.cpp, nipath_console.cpp.

// Turns '/' into '\\' and drops repeated separators after the first two characters, so a UNC prefix survives.
// Returns whether the text changed. Null is ignored, as in the reference.
bool path_standardize(char* path);

// Replaces every "\.\" with "\" by shifting the tail left, then rescans.
void path_remove_dot_slash(char* path);

// False for a leading separator or a drive letter followed by ':'; true otherwise, including for short strings.
bool path_is_relative(const char* path);

// Returns the pointer past a UNC, root or drive prefix. The reference added one past strchr without a null check; here
// a malformed UNC path with no separator returns the terminator instead.
char* path_skip_prefix(char* path);
