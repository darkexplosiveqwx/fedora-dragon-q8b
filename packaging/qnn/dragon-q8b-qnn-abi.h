// SPDX-License-Identifier: MIT
//
// The parts of the Qualcomm QNN C API that dragon-q8b-qnn-compat.c and
// dragon-q8b-qnn-check.c use, declared from QNN's documented ABI (QNN API
// 2.x: QnnInterface.h, QnnGraph.h and HTP/QnnHtpGraph.h, which are not
// redistributable). QNN keeps these binary compatible within API major
// version 2: structures and the interface function table only grow at the
// end. The offsets below were checked against the QAIRT 2.53 headers.

#ifndef DRAGON_Q8B_QNN_ABI_H
#define DRAGON_Q8B_QNN_ABI_H

#include <stddef.h>
#include <stdint.h>

#define QNN_SUCCESS 0
#define QNN_BACKEND_ID_HTP 6
#define QNN_API_MAJOR 2
#define QNN_GRAPH_CONFIG_OPTION_CUSTOM 0
#define QNN_HTP_GRAPH_CONFIG_OPTION_VTCM_SIZE_IN_MB 3
#define QNN_HTP_GRAPH_CONFIG_OPTION_VTCM_SIZE_IN_BYTES 10

typedef uint64_t qnn_error;

struct qnn_version {
    uint32_t major, minor, patch;
};

// QnnInterface_t. The function table (QNN_INTERFACE_VER_NAME) follows the
// version fields; graphCreate is its 16th entry, after propertyHasCapability,
// eight backend and six context functions.
struct qnn_interface {
    uint32_t backend_id;
    const char *provider_name;
    struct qnn_version core_api, backend_api;
    void *functions[];
};
#define QNN_GRAPH_CREATE_INDEX 15

// QnnGraph_Config_t
struct qnn_graph_config {
    int32_t option;
    union {
        const void *custom;
        uint64_t align;
    } u;
};

// QnnHtpGraph_CustomConfig_t, padded to its full size: the backend may copy
// the whole structure.
struct qnn_htp_graph_config {
    int32_t option;
    union {
        uint32_t vtcm_size_in_mb;
        uint64_t align;
        unsigned char size[48];
    } u;
};

_Static_assert(offsetof(struct qnn_interface, functions) == 40, "QnnInterface_t");
_Static_assert(sizeof(struct qnn_graph_config) == 16, "QnnGraph_Config_t");
_Static_assert(offsetof(struct qnn_graph_config, u) == 8, "QnnGraph_Config_t");
_Static_assert(sizeof(struct qnn_htp_graph_config) == 56, "QnnHtpGraph_CustomConfig_t");
_Static_assert(offsetof(struct qnn_htp_graph_config, u) == 8, "QnnHtpGraph_CustomConfig_t");

// QnnGraph_create
typedef qnn_error (*qnn_graph_create_fn)(void *context, const char *name,
                                         const struct qnn_graph_config **config,
                                         void **graph);
// QnnInterface_getProviders
typedef qnn_error (*qnn_get_providers_fn)(const struct qnn_interface ***providers,
                                          uint32_t *count);

#endif
