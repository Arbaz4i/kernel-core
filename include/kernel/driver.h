#ifndef KERNEL_DRIVER_H
#define KERNEL_DRIVER_H

#include "types.h"

typedef enum {
    DEV_TYPE_CHAR = 1,
    DEV_TYPE_BLOCK,
    DEV_TYPE_BUS,
    DEV_TYPE_NET,
} device_type_t;

typedef struct device device_t;
typedef struct driver driver_t;

typedef struct device_ops {
    kstatus_t (*read)(device_t *dev, void *buf, size_t len, uint64_t offset, size_t *out_read);
    kstatus_t (*write)(device_t *dev, const void *buf, size_t len, uint64_t offset, size_t *out_written);
    kstatus_t (*ioctl)(device_t *dev, uint32_t cmd, void *arg);
} device_ops_t;

struct device {
    const char         *name;
    const char         *compatible;
    device_type_t       type;
    paddr_t             mmio_base;
    size_t              mmio_size;
    int32_t             irq;
    void               *priv;
    driver_t           *driver;
    const device_ops_t *ops;
    device_t           *next;
};

struct driver {
    const char  *name;
    const char  *match_compatible;
    kstatus_t  (*probe)(device_t *dev);
    void       (*remove)(device_t *dev);
    kstatus_t  (*suspend)(device_t *dev);
    kstatus_t  (*resume)(device_t *dev);
    driver_t    *next;
};

kstatus_t device_register(device_t *dev);
kstatus_t driver_register(driver_t *drv);
void      driver_unregister(driver_t *drv);
device_t *device_find(const char *name);

typedef struct loaded_module {
    void        *image_base;
    size_t       image_size;
    driver_t    *driver;
    kstatus_t  (*init_fn)(void);
    void       (*exit_fn)(void);
} loaded_module_t;

kstatus_t module_load_from_memory(const void *elf_data, size_t elf_size, loaded_module_t **out_mod);
kstatus_t module_unload(loaded_module_t *mod);

#endif
