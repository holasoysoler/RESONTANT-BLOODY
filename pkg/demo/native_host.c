// SPDX-License-Identifier: MIT
// Host stubs for the native demo runner: the VIBE FM SDK C glue calls these host services,
// which the browser/device runtime provides in the wasm build.
#include <stddef.h>

void vibe_host_log(const char *s, int len) { (void)s; (void)len; }
void vibe_host_request(int what) { (void)what; }
int vibe_host_store(int op, const char *name, int name_len, void *data, int len) {
  (void)op; (void)name; (void)name_len; (void)data; (void)len;
  return -1;
}
