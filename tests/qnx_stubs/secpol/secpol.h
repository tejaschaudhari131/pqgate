#ifndef PQGATE_STUB_SECPOL_SECPOL_H
#define PQGATE_STUB_SECPOL_SECPOL_H

#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/resmgr.h>
#include <stdbool.h>

typedef struct _secpol_file secpol_file_t;

int secpol_resmgr_attach(secpol_file_t *handle,
                         dispatch_t *dpp,
                         resmgr_attr_t *attr,
                         const char *path,
                         enum _file_type file_type,
                         unsigned flags,
                         const resmgr_connect_funcs_t *connect_funcs,
                         const resmgr_io_funcs_t *io_funcs,
                         iofunc_attr_t *iofunc_attr,
                         bool *perms_set);

#endif
