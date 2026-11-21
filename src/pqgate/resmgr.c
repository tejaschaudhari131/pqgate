/* SPDX-License-Identifier: Apache-2.0 */
#include "resmgr.h"

#include "state.h"
#include "trust.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static pqgate_status_t write_applied(const char *path, const uint8_t *payload, size_t len)
{
    FILE *f;
    char tmp[512];
    int n;

    if (path == NULL || path[0] == '\0') {
        return PQGATE_OK;
    }
    n = snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if (n < 0 || (size_t)n >= sizeof(tmp)) {
        return PQGATE_ERR_IO;
    }
    f = fopen(tmp, "wb");
    if (f == NULL) {
        return PQGATE_ERR_IO;
    }
    if (fwrite(payload, 1, len, f) != len) {
        fclose(f);
        remove(tmp);
        return PQGATE_ERR_IO;
    }
    if (fclose(f) != 0) {
        remove(tmp);
        return PQGATE_ERR_IO;
    }
    if (rename(tmp, path) != 0) {
        remove(tmp);
        return PQGATE_ERR_IO;
    }
    return PQGATE_OK;
}

pqgate_status_t pqgate_accept_bundle(const pqgate_server_cfg_t *cfg,
                                     const uint8_t *bundle, size_t len)
{
    pqgate_bundle_view_t view;
    pqgate_status_t st;
    uint8_t pk[PQGATE_PK_LEN];
    uint32_t last = 0;
    uint32_t next = 0;
    const uint8_t *payload = NULL;
    size_t payload_len = 0;

    if (cfg == NULL || cfg->trust_dir == NULL || cfg->state_dir == NULL) {
        return PQGATE_ERR_USAGE;
    }

    st = pqgate_bundle_parse(bundle, len, &view);
    if (st != PQGATE_OK) {
        return st;
    }

    st = pqgate_trust_find(cfg->trust_dir, view.key_id, pk);
    if (st != PQGATE_OK) {
        return st;
    }

    st = pqgate_state_load(cfg->state_dir, view.key_id, &last);
    if (st != PQGATE_OK) {
        return st;
    }

    st = pqgate_bundle_verify(bundle, len, pk, last, &next, &payload, &payload_len);
    if (st != PQGATE_OK) {
        return st;
    }

    st = write_applied(cfg->applied_path, payload, payload_len);
    if (st != PQGATE_OK) {
        return st;
    }

    return pqgate_state_store(cfg->state_dir, view.key_id, next);
}

/* ------------------------------------------------------------------------- */
#if defined(__QNX__)
/* QNX 8.0 resource manager at /dev/pqgate.
 *
 * An authorized updater writes a complete bundle (one or more write()
 * calls, committed on close). The gate verifies the ML-DSA-65
 * signature, rejects rollback, and publishes the payload for the mock
 * ECU. Attach uses secpol_resmgr_attach() so a security policy can set
 * ownership and, once pushed, confine who may connect to the channel.
 *
 * APIs: dispatch_create_channel, iofunc_func_init, iofunc_attr_init,
 *       secpol_resmgr_attach, dispatch_block / dispatch_handler.
 * See: QNX SDP 8.0 "The basic skeleton of a resource manager" and
 *      secpol_resmgr_attach() in the System Security Guide.
 */

/* Custom OCB must be named before iofunc.h so the io_* prototypes
 * use our type. The official pattern is #define IOFUNC_OCB_T. */
struct pqgate_ocb;
#define IOFUNC_OCB_T struct pqgate_ocb
#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <sys/resmgr.h>
#include <sys/procmgr.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <secpol/secpol.h>

struct pqgate_ocb {
    iofunc_ocb_t hdr;
    uint8_t *buf;
    size_t len;
    size_t cap;
    pqgate_status_t last_status;
};
typedef struct pqgate_ocb pqgate_ocb_t;

static const pqgate_server_cfg_t *g_cfg;

static IOFUNC_OCB_T *pqgate_ocb_calloc(resmgr_context_t *ctp, iofunc_attr_t *attr)
{
    (void)ctp;
    (void)attr;
    return calloc(1, sizeof(pqgate_ocb_t));
}

static void pqgate_ocb_free(IOFUNC_OCB_T *ocb)
{
    pqgate_ocb_t *p = (pqgate_ocb_t *)ocb;
    if (p != NULL) {
        free(p->buf);
        free(p);
    }
}

static int io_write(resmgr_context_t *ctp, io_write_t *msg, pqgate_ocb_t *ocb)
{
    size_t nbytes;
    size_t need;
    int status;

    status = iofunc_write_verify(ctp, msg, (iofunc_ocb_t *)ocb, NULL);
    if (status != EOK) {
        return status;
    }
    nbytes = msg->i.nbytes;
    if (nbytes == 0) {
        _IO_SET_WRITE_NBYTES(ctp, 0);
        return EOK;
    }
    {
        size_t max = (size_t)PQGATE_MAX_PAYLOAD + (size_t)PQGATE_HEADER_LEN
                     + (size_t)PQGATE_SIG_LEN;
        if (nbytes > max || ocb->len > max - nbytes) {
            return EFBIG;
        }
    }
    need = ocb->len + nbytes;
    if (need > ocb->cap) {
        size_t cap = ocb->cap ? ocb->cap : 4096;
        uint8_t *nbuf;
        while (cap < need) {
            cap *= 2;
        }
        nbuf = realloc(ocb->buf, cap);
        if (nbuf == NULL) {
            return ENOMEM;
        }
        ocb->buf = nbuf;
        ocb->cap = cap;
    }
    if (resmgr_msgread(ctp, ocb->buf + ocb->len, nbytes, sizeof(msg->i)) != (int)nbytes) {
        return EIO;
    }
    ocb->len += nbytes;
    _IO_SET_WRITE_NBYTES(ctp, nbytes);
    return EOK;
}

static int status_to_errno(pqgate_status_t st)
{
    switch (st) {
    case PQGATE_OK:              return EOK;
    case PQGATE_ERR_DENIED:      return EACCES;
    case PQGATE_ERR_ROLLBACK:    return EPERM;
    case PQGATE_ERR_NOMEM:       return ENOMEM;
    case PQGATE_ERR_IO:          return EIO;
    case PQGATE_ERR_SIGNATURE:
    case PQGATE_ERR_FORMAT:
    case PQGATE_ERR_UNSUPPORTED:
    case PQGATE_ERR_UNKNOWN_KEY:
    case PQGATE_ERR_WRONG_KEY:   return EBADMSG;
    default:                     return EINVAL;
    }
}

static int io_close_ocb(resmgr_context_t *ctp, void *reserved, pqgate_ocb_t *ocb)
{
    int rc;
    pqgate_status_t st = PQGATE_OK;

    if (ocb->len > 0) {
        st = pqgate_accept_bundle(g_cfg, ocb->buf, ocb->len);
        ocb->last_status = st;
        if (st == PQGATE_OK) {
            fprintf(stderr, "pqgate: accepted update (%zu bytes)\n", ocb->len);
        } else {
            fprintf(stderr, "pqgate: rejected update: %s\n",
                    pqgate_status_str(st));
        }
    }
    /* iofunc_close_ocb_default frees the OCB (via ocb_free) because
     * iofunc_ocb_t is the first field. Do not use `ocb` after this. */
    rc = iofunc_close_ocb_default(ctp, reserved, (iofunc_ocb_t *)ocb);
    if (rc != EOK) {
        return rc;
    }
    return status_to_errno(st);
}

static int io_read(resmgr_context_t *ctp, io_read_t *msg, pqgate_ocb_t *ocb)
{
    /* A simple status channel: after a write+close, a later open+read
     * is not how we report the write result (close already committed).
     * Reading /dev/pqgate returns the path of the last applied payload
     * or a one-line status. For the demo, ECU uses --applied or
     * /dev/pqgate-applied. Here we return a short text status. */
    const char *s;
    char line[256];
    int n;
    int status;
    size_t off;

    status = iofunc_read_verify(ctp, msg, (iofunc_ocb_t *)ocb, NULL);
    if (status != EOK) {
        return status;
    }
    s = (ocb->last_status == PQGATE_OK) ? "ok" : pqgate_status_str(ocb->last_status);
    n = snprintf(line, sizeof(line), "%s\n", s);
    off = ocb->hdr.offset;
    if (off >= (size_t)n) {
        _IO_SET_READ_NBYTES(ctp, 0);
        return EOK;
    }
    if (resmgr_msgwrite(ctp, line + off, (size_t)n - off, 0) < 0) {
        return EIO;
    }
    _IO_SET_READ_NBYTES(ctp, (int)((size_t)n - off));
    ocb->hdr.offset += ((size_t)n - off);
    return EOK;
}

int pqgate_run_server(const pqgate_server_cfg_t *cfg)
{
    dispatch_t *dpp;
    dispatch_context_t *ctp;
    resmgr_connect_funcs_t connect_func;
    resmgr_io_funcs_t io_func;
    resmgr_attr_t rattr;
    static iofunc_attr_t attr;
    static iofunc_funcs_t ocb_funcs;
    static iofunc_mount_t mount;
    const char *path;
    int id;
    int able;

    if (cfg == NULL) {
        return -1;
    }
    g_cfg = cfg;
    path = (cfg->device != NULL) ? cfg->device : "/dev/pqgate";

    /* PATHSPACE is required to register /dev/pqgate. PUBLIC_CHANNEL is
     * required for a non-private dispatch channel. When a secpol is
     * already pushed, these may already be granted to pqgate_t and this
     * call can return EPERM; attach is still attempted. */
    able = procmgr_ability(0,
            PROCMGR_ADN_ROOT | PROCMGR_AOP_ALLOW | PROCMGR_AID_PATHSPACE,
            PROCMGR_ADN_ROOT | PROCMGR_AOP_ALLOW | PROCMGR_AID_PUBLIC_CHANNEL,
            PROCMGR_AID_EOL);
    if (able != EOK) {
        fprintf(stderr, "pqgate: procmgr_ability(PATHSPACE/PUBLIC_CHANNEL) "
                        "returned %d (%s); continuing (a pushed policy may "
                        "already grant them)\n",
                able, strerror(errno));
    }

    dpp = dispatch_create_channel(-1, DISPATCH_FLAG_NOLOCK);
    if (dpp == NULL) {
        fprintf(stderr, "pqgate: dispatch_create_channel failed: %s\n", strerror(errno));
        return -1;
    }

    memset(&ocb_funcs, 0, sizeof(ocb_funcs));
    ocb_funcs.nfuncs = _IOFUNC_NFUNCS;
    ocb_funcs.ocb_calloc = pqgate_ocb_calloc;
    ocb_funcs.ocb_free = pqgate_ocb_free;

    if (iofunc_mount_init(&mount, sizeof(mount)) != 0) {
        fprintf(stderr, "pqgate: iofunc_mount_init failed: %s\n", strerror(errno));
        return -1;
    }
    mount.funcs = &ocb_funcs;
    mount.conf |= IOFUNC_PC_ACL | IOFUNC_PC_CHOWN_RESTRICTED;

    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_func,
                     _RESMGR_IO_NFUNCS, &io_func);
    iofunc_attr_init(&attr, S_IFNAM | 0660, 0, 0);
    attr.mount = &mount;

    io_func.write = io_write;
    io_func.read = io_read;
    io_func.close_ocb = io_close_ocb;

    /* A typical signed bundle is >3 KiB (ML-DSA-65 sig is 3309 bytes).
     * Set a receive buffer large enough for a small demo write in one
     * message; io_write still accumulates chunked writes. */
    memset(&rattr, 0, sizeof(rattr));
    rattr.nparts_max = 1;
    rattr.msg_max_size = 64 * 1024;

    /* secpol_resmgr_attach behaves like resmgr_attach if no policy is present. */
    id = secpol_resmgr_attach(NULL, dpp, &rattr, path, _FTYPE_ANY, 0,
                              &connect_func, &io_func, &attr, NULL);
    if (id == -1) {
        fprintf(stderr, "pqgate: secpol_resmgr_attach(%s) failed: %s\n",
                path, strerror(errno));
        return -1;
    }
    fprintf(stderr, "pqgate: attached %s (write a PQGate bundle, close to commit)\n", path);

    ctp = dispatch_context_alloc(dpp);
    if (ctp == NULL) {
        fprintf(stderr, "pqgate: dispatch_context_alloc failed: %s\n", strerror(errno));
        return -1;
    }
    for (;;) {
        if (dispatch_block(ctp) == NULL) {
            if (errno == EINTR) {
                continue;
            }
            fprintf(stderr, "pqgate: dispatch_block failed: %s\n", strerror(errno));
            return -1;
        }
        (void)dispatch_handler(ctp);
    }
}

#else /* !__QNX__ — POSIX host fallback */

#include "hostproto.h"

#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

static void handle_client(int fd, const pqgate_server_cfg_t *cfg)
{
    uint8_t *bundle = NULL;
    size_t length = 0;
    pqgate_status_t st;

    st = pqgate_host_recv(fd, cfg->auth_token, cfg->auth_token_len, &bundle, &length);
    if (st != PQGATE_OK) {
        if (st == PQGATE_ERR_DENIED) {
            fprintf(stderr, "pqgate: unauthorized client: access denied "
                            "(host stand-in for secpol connect deny)\n");
        } else {
            fprintf(stderr, "pqgate: rejected request: %s\n", pqgate_status_str(st));
        }
        (void)pqgate_host_reply(fd, st);
        free(bundle);
        return;
    }

    st = pqgate_accept_bundle(cfg, bundle, length);
    if (st == PQGATE_OK) {
        fprintf(stderr, "pqgate: accepted update (%zu bytes)\n", length);
    } else {
        fprintf(stderr, "pqgate: rejected update: %s\n", pqgate_status_str(st));
    }
    (void)pqgate_host_reply(fd, st);
    free(bundle);
}

int pqgate_run_server(const pqgate_server_cfg_t *cfg)
{
    int sfd;
    struct sockaddr_un addr;
    const char *sock;

    if (cfg == NULL) {
        return -1;
    }
    sock = (cfg->socket_path != NULL) ? cfg->socket_path : "/tmp/pqgate.sock";

    sfd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sfd < 0) {
        perror("socket");
        return -1;
    }
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    if (strlen(sock) >= sizeof(addr.sun_path)) {
        fprintf(stderr, "pqgate: socket path too long\n");
        close(sfd);
        return -1;
    }
    memcpy(addr.sun_path, sock, strlen(sock) + 1);
    unlink(sock);
    if (bind(sfd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        perror("bind");
        close(sfd);
        return -1;
    }
    (void)chmod(sock, 0660);
    if (listen(sfd, 8) != 0) {
        perror("listen");
        close(sfd);
        return -1;
    }
    fprintf(stderr, "pqgate: listening on unix socket %s (host fallback; QNX uses /dev/pqgate)\n", sock);
    if (cfg->auth_token_len > 0) {
        fprintf(stderr, "pqgate: auth token required (secpol stand-in)\n");
    }

    for (;;) {
        int cfd = accept(sfd, NULL, NULL);
        if (cfd < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("accept");
            close(sfd);
            unlink(sock);
            return -1;
        }
        handle_client(cfd, cfg);
        close(cfd);
    }
}

#endif /* __QNX__ */
