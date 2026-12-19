#ifndef REBAX_NATIVE_DISCOVERY_H
#define REBAX_NATIVE_DISCOVERY_H
#include <stddef.h>
int export_is_reserved_name(const char *name);
void export_prelude_flags(const char *src_dir, char *out, size_t cap);
int export_native_discover(const char *source_root, const char *sdk_root);
int export_native_unresolved_count(void);
const char *export_native_unresolved_at(int index);
int export_native_finish(const char *src_dir);
int export_native_main_count(const char *dir);
int export_native_section_count(void);
void export_native_resolve_sdk_flags(const char *sdk_root);
#endif
