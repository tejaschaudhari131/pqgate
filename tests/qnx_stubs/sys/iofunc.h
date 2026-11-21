#ifndef PQGATE_STUB_SYS_IOFUNC_H
#define PQGATE_STUB_SYS_IOFUNC_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include <sys/stat.h>
#ifndef S_IFNAM
#define S_IFNAM 0x5000
#endif

#ifndef IOFUNC_OCB_T
#define IOFUNC_OCB_T iofunc_ocb_t
#endif
#ifndef IOFUNC_ATTR_T
#define IOFUNC_ATTR_T iofunc_attr_t
#endif
#ifndef RESMGR_OCB_T
#define RESMGR_OCB_T IOFUNC_OCB_T
#endif

#include <sys/resmgr.h>

#ifndef IOFUNC_OCB_T
#define IOFUNC_OCB_T iofunc_ocb_t
#endif
#ifndef IOFUNC_ATTR_T
#define IOFUNC_ATTR_T iofunc_attr_t
#endif
#ifndef IOFUNC_MOUNT_T
#define IOFUNC_MOUNT_T iofunc_mount_t
#endif

#ifndef _IOFUNC_NFUNCS
#define _IOFUNC_NFUNCS 6
#endif

#ifndef IOFUNC_PC_ACL
#define IOFUNC_PC_ACL 0x0001
#endif
#ifndef IOFUNC_PC_CHOWN_RESTRICTED
#define IOFUNC_PC_CHOWN_RESTRICTED 0x0002
#endif

typedef struct _iofunc_ocb {
    off_t offset;
} iofunc_ocb_t;

typedef struct _iofunc_attr {
    struct _iofunc_mount *mount;
} iofunc_attr_t;

typedef struct _iofunc_funcs {
    unsigned nfuncs;
    IOFUNC_OCB_T *(*ocb_calloc)(resmgr_context_t *ctp, IOFUNC_ATTR_T *attr);
    void (*ocb_free)(IOFUNC_OCB_T *ocb);
    int (*attr_lock)(IOFUNC_ATTR_T *attr);
    int (*attr_unlock)(IOFUNC_ATTR_T *attr);
    int (*attr_trylock)(IOFUNC_ATTR_T *attr);
} iofunc_funcs_t;

typedef struct _iofunc_mount {
    uint32_t flags;
    uint32_t conf;
    dev_t dev;
    int32_t blocksize;
    iofunc_funcs_t *funcs;
    void *power;
    size_t size;
    uint32_t ext_flags;
    uint32_t timeres;
    uint64_t reserved[4];
} iofunc_mount_t;

void iofunc_func_init(unsigned nconnect, resmgr_connect_funcs_t *connect,
                      unsigned nio, resmgr_io_funcs_t *io);
void iofunc_attr_init(iofunc_attr_t *attr, mode_t mode,
                      iofunc_attr_t *dattr, void *info);
int iofunc_mount_init(iofunc_mount_t *mountp, size_t size);
int iofunc_write_verify(resmgr_context_t *ctp, io_write_t *msg,
                        iofunc_ocb_t *ocb, int *nonblock);
int iofunc_read_verify(resmgr_context_t *ctp, io_read_t *msg,
                       iofunc_ocb_t *ocb, int *nonblock);
int iofunc_close_ocb_default(resmgr_context_t *ctp, void *reserved,
                             iofunc_ocb_t *ocb);

#endif
