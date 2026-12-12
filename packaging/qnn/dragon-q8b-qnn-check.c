// SPDX-License-Identifier: MIT
//
// Used by "dragon-q8b-qnn verify": loads a QNN backend library the way QNN
// applications do and reports whether graphCreate in its HTP interface goes
// through libdragon-q8b-qnn-compat.so, that is, whether HTP graphs get the
// board's VTCM size, and which soc_id QNN reads afterwards. It does not use
// the NPU.
//
// Usage: dragon-q8b-qnn-check BACKEND_LIBRARY
// Exit status: 0 when the wrapper is in place, 2 when it is not, 1 on error.

#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

#include "dragon-q8b-qnn-abi.h"

#define COMPAT_LIBRARY "libdragon-q8b-qnn-compat.so"

// QNN reads the soc_id once the backend is loaded, so this is what it sees.
static void print_soc_id(void)
{
    FILE *file = fopen("/sys/devices/soc0/soc_id", "r");
    char line[32];

    if (file && fgets(line, sizeof(line), file))
        printf("soc_id: %s", line);
    if (file)
        fclose(file);
}

int main(int argc, char **argv)
{
    const struct qnn_interface **providers = NULL;
    qnn_get_providers_fn get_providers;
    uint32_t count = 0, i;
    void *backend;

    if (argc != 2) {
        fprintf(stderr, "usage: %s BACKEND_LIBRARY\n", argv[0]);
        return 1;
    }
    backend = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!backend) {
        fprintf(stderr, "cannot load %s: %s\n", argv[1], dlerror());
        return 1;
    }
    get_providers = (qnn_get_providers_fn)dlsym(backend, "QnnInterface_getProviders");
    if (!get_providers) {
        fprintf(stderr, "%s is not a QNN backend\n", argv[1]);
        return 1;
    }
    if (get_providers(&providers, &count) != QNN_SUCCESS || !providers) {
        fprintf(stderr, "%s returned no QNN interface\n", argv[1]);
        return 1;
    }
    for (i = 0; i < count; i++) {
        const struct qnn_interface *provider = providers[i];
        const char *name;
        Dl_info info;

        if (!provider || provider->backend_id != QNN_BACKEND_ID_HTP)
            continue;
        printf("QNN API %u.%u.%u\n", provider->core_api.major, provider->core_api.minor,
               provider->core_api.patch);
        print_soc_id();
        if (provider->core_api.major != QNN_API_MAJOR ||
            !dladdr(provider->functions[QNN_GRAPH_CREATE_INDEX], &info)) {
            printf("graphCreate: not found\n");
            return 2;
        }
        printf("graphCreate: %s\n", info.dli_fname);
        name = strrchr(info.dli_fname, '/');
        name = name ? name + 1 : info.dli_fname;
        return strcmp(name, COMPAT_LIBRARY) == 0 ? 0 : 2;
    }
    fprintf(stderr, "%s has no HTP interface\n", argv[1]);
    return 1;
}
