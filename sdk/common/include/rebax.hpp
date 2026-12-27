/* Rebax C++ convenience wrapper; it intentionally uses no exceptions or RTTI. */
#ifndef REBAX_HPP
#define REBAX_HPP
#include "rebax.h"
namespace rebax {
inline bool init() { return rebax_init() != 0; }
inline bool begin_frame() { return rebax_begin_frame() != 0; }
inline void end_frame() { rebax_end_frame(); }
inline void shutdown() { rebax_shutdown(); }
inline void quit() { rebax_quit(); }
inline void log(const char *message) { rebax_log(message); }
inline float delta_time() { return rebax_delta_time(); }
inline bool key_down(int key) { return rebax_key_down(key) != 0; }
inline bool key_pressed(int key) { return rebax_key_pressed(key) != 0; }
}
#endif
