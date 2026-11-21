#ifndef PQGATE_STUB_SYS_RESMGR_H
#define PQGATE_STUB_SYS_RESMGR_H
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#ifndef RESMGR_OCB_T
#define RESMGR_OCB_T void
#endif

#ifndef _RESMGR_CONNECT_NFUNCS
#define _RESMGR_CONNECT_NFUNCS 16
#endif
#ifndef _RESMGR_IO_NFUNCS
#define _RESMGR_IO_NFUNCS 32
#endif

enum _file_type { _FTYPE_ANY = 0 };

typedef struct _resmgr_context {
    int dummy;
} resmgr_context_t;

typedef struct _resmgr_attr {
    unsigned flags;
    unsigned nparts_max;
    unsigned msg_max_size;
} resmgr_attr_t;

struct _io_write {
    unsigned nbytes;
};
typedef struct {
    struct _io_write i;
} io_write_t;

struct _io_read {
    unsigned nbytes;
};
typedef struct {
    struct _io_read i;
} io_read_t;

typedef struct _resmgr_connect_funcs {
    unsigned nfuncs;
    int dummy;
} resmgr_connect_funcs_t;

typedef struct _resmgr_io_funcs {
    unsigned nfuncs;
    int (*read)(resmgr_context_t *, io_read_t *, RESMGR_OCB_T *);
    int (*write)(resmgr_context_t *, io_write_t *, RESMGR_OCB_T *);
    int unused1;
    int unused2;
    int (*close_ocb)(resmgr_context_t *, void *, RESMGR_OCB_T *);
} resmgr_io_funcs_t;

#define _IO_SET_WRITE_NBYTES(ctp, n) ((void)(ctp), (void)(n))
#define _IO_SET_READ_NBYTES(ctp, n)  ((void)(ctp), (void)(n))

int resmgr_msgread(resmgr_context_t *ctp, void *buf, size_t nbytes, size_t offset);
int resmgr_msgwrite(resmgr_context_t *ctp, const void *buf, size_t nbytes, size_t offset);

#endif
