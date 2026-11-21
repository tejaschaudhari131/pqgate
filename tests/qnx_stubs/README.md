# QNX header stubs (syntax check only)

These headers are **not** the QNX SDP and must not be used to
produce a target binary. They exist so the `__QNX__` path in
`src/pqgate/resmgr.c` can be compiled with host `gcc -fsyntax-only`
before the SDP is installed.

The types and prototypes match the QNX SDP 8.0 documentation we
consulted (resource-manager skeleton, `secpol_resmgr_attach`,
`procmgr_ability`, extended OCB / `iofunc_mount_init`). Field
layouts and additional members may differ from the real headers;
this check only catches missing includes, typo'd identifiers, and
obvious prototype mistakes.

See `docs/qnx-compile-notes.md` for remaining uncertainties.
