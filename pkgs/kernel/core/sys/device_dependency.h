/*- SPDX-License-Identifier: BSD-2-Clause */
#ifndef _SYS_DEVICE_DEPENDENCY_H_
#define _SYS_DEVICE_DEPENDENCY_H_

/* Native newbus sibling dependencies. All operations require bus_topo_lock().
 * A dependency orders supplier before consumer on resume and the reverse on
 * suspend. Managed dependencies also detach the consumer before its supplier.
 * Cross-bus dependencies are refused, rather than partially ordered.
 * The owner must delete every returned handle, including after device removal;
 * removal invalidates its endpoints but retains the handle until deletion.
 */
struct device_dependency;
#define DEVICE_DEPENDENCY_MANAGED 1u
extern const unsigned device_dependency_version;
int device_dependency_add(device_t, device_t, unsigned,
    struct device_dependency **);
void device_dependency_del(struct device_dependency *);
int device_dependency_sort(device_t, device_t *, int);
int device_dependency_unbind(device_t);
#endif
