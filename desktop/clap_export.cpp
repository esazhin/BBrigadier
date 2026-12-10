// clap_export.cpp - Thin CLAP entry symbol file for clap-wrapper's clap-first CMake build.
// Recompiled per plugin format (CLAP, VST3) and linked against the bbrigadier-impl static library.
#include <clap/clap.h>

extern bool excitebbd_clap_init(const char* path);
extern void excitebbd_clap_deinit(void);
extern const void* excitebbd_clap_get_factory(const char* id);

extern "C"
{
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wattributes"
#endif

extern const CLAP_EXPORT struct clap_plugin_entry clap_entry = {
    CLAP_VERSION,
    excitebbd_clap_init,
    excitebbd_clap_deinit,
    excitebbd_clap_get_factory
};

#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif
}
