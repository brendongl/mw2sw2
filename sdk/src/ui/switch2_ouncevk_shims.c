/**
 * MW2SW2: OunceVK (Switch 2) in place of mw2nx's patched Mesa NVK (patches/mesa-mw2nx.patch).
 * The renderer reads two symbols that only that NVK defines. Here they say "not available", which the renderer
 * already handles: vertices are byte-swapped on the CPU instead of decoded big-endian by the driver, and the
 * pipeline cache is saved whole.
 */
#include <stdint.h>

#if defined(__SWITCH2__)
const uint32_t nvk_mw2nx_xenos_vertex_decode = 0;  /* mw2mp_native_draws.cpp: != 1 -> in-place vertices off */
uint32_t vk_mw2nx_pipeline_cache_drop_unread = 0; /* written by the renderer; OunceVK does not read it */
#endif
