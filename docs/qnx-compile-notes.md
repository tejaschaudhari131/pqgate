# QNX resource-manager compile notes

The `__QNX__` path in `src/pqgate/resmgr.c` has been reviewed
against the QNX SDP 8.0 documentation (resource-manager skeleton,
`secpol_resmgr_attach`, extended OCBs / `iofunc_mount_init`,
`procmgr_ability`, `resmgr_attach` ability requirements). It has
**not** yet been compiled with `qcc` or run on a target. This
file records what was aligned with the docs and what remains
uncertain until the SDP is installed.

A host `gcc -fsyntax-only` check with the stub headers in
`tests/qnx_stubs/` is wired as the `qnx_resmgr_syntax` ctest.
Those stubs are not the SDK.

## Aligned with the 8.0 docs

- `dispatch_create_channel(-1, DISPATCH_FLAG_NOLOCK)` as in the
  official 8.0 skeleton (equivalent to `dispatch_create()`).
- `iofunc_func_init` / `iofunc_attr_init(..., S_IFNAM | 0660, 0, 0)`.
- `#define IOFUNC_OCB_T` **before** including `<sys/iofunc.h>`,
  with `iofunc_ocb_t` as the first field of the extended OCB.
- Custom `ocb_calloc` / `ocb_free` installed via `iofunc_funcs_t`
  (`nfuncs = _IOFUNC_NFUNCS`) and `iofunc_mount_init` +
  `mount.funcs`. `IOFUNC_PC_ACL` is set so
  `secpol_resmgr_attach` may apply ACLs (documented requirement).
  `IOFUNC_PC_CHOWN_RESTRICTED` is also set.
- `secpol_resmgr_attach(...)` with a non-NULL path; falls back
  to `resmgr_attach` when no policy is present (documented).
- Link `-lsecpol` (CMake, QNX builds) and `-lsocket` (toolchain).
- `-D_QNX_SOURCE` in `cmake/qnx.toolchain.cmake`.
- Explicit `procmgr_ability` request for `PROCMGR_AID_PATHSPACE`
  and `PROCMGR_AID_PUBLIC_CHANNEL` (both are documented as
  required to attach a name and to create a public channel).
  On failure we log and still attempt the attach, because a
  pushed policy may already have granted them to `pqgate_t`.
- `resmgr_attr_t.msg_max_size = 64 KiB` so a typical ML-DSA-65
  bundle (~3.3 KiB signature plus payload) can arrive in one
  write. `io_write` still accumulates chunked writes and caps
  the total at the bundle size limit.
- `dispatch_block` retries on `EINTR`.

## Remaining uncertainties (blocked on the SDP)

1. **First `qcc` build.** Stub headers only check identifiers and
   prototypes. Real structure layouts, `msg_max_size` defaults,
   and hidden reserved fields may differ.
2. **`procmgr_ability` vs a pushed policy.** Granting privileged
   abilities to self requires `PROCMGR_AID_ABLE_PRIV` (root
   usually has it). With a strict policy already pushed, the
   call may return `EPERM`. We treat that as non-fatal, but we
   have not observed the actual errno or whether attach then
   succeeds solely from the `pathspace` type rule.
3. **`PROCMGR_AID_PUBLIC_CHANNEL`.** Documented as required for
   a public (non-`_NTO_CHF_PRIVATE`) channel. Whether
   `dispatch_create_channel(-1, DISPATCH_FLAG_NOLOCK)` needs it
   on a stock QSTI, and whether our policy must list
   `public_channel` as well as `pathspace`, is unverified.
4. **`close()` status.** `io_close_ocb` maps a rejected bundle
   to an errno (`EBADMSG` / `EPERM` / …) after
   `iofunc_close_ocb_default`. It is unclear whether that
   status is visible to `cat bundle > /dev/pqgate`. The client
   should still treat a rejected update as rejected from the
   gate’s log and the absence of a new applied payload.
5. **Large writes vs `msg_max_size`.** If a client `write()`s
   more than 64 KiB in one call, the library may split, fail,
   or require a larger `msg_max_size`. Raise it if needed.
   `dispatch_context_alloc` must happen *after* attach with
   the final size (documented; we do this).
6. **`libsecpol` on the QSTI.** `-lsecpol` must be present on
   the target image or linked from the SDP sysroot. A minimal
   IFS that omits it will fail at link or load time.
7. **`/dev/urandom`.** The RNG path uses the QNX `random`
   service, not `getrandom()`. The QSTI usually starts it; if
   not, `random -t -p` (or equivalent) is required.
8. **C99 / `qcc` warnings.** The host syntax check uses GNU
   gcc. `qcc` may be stricter about pointer types, designated
   initializers, or `-Werror` defaults in some configurations.
9. **Second attach `/dev/pqgate-applied`.** The policy mentions
   it; the resource manager does not yet attach that extra
   name. The mock ECU reads a published file instead. Adding
   the second attach is optional polish after the first QEMU
   run.

Until items 1–3 are checked on a real SDP install, any
Devpost or demo claim that PQGate “runs on QNX 8.0” should
stay marked TODO.
