#ifndef PQGATE_STUB_SYS_PROCMGR_H
#define PQGATE_STUB_SYS_PROCMGR_H

#include <sys/types.h>

#define PROCMGR_AID_EOL            0u
#define PROCMGR_AID_PATHSPACE      1u
#define PROCMGR_AID_PUBLIC_CHANNEL 2u

#define PROCMGR_AOP_ALLOW  (1u << 16)
#define PROCMGR_AOP_DENY   (1u << 17)
#define PROCMGR_AOP_LOCK   (1u << 18)

#define PROCMGR_ADN_ROOT    (1u << 24)
#define PROCMGR_ADN_NONROOT (1u << 25)

int procmgr_ability(pid_t pid, unsigned ability, ...);

#endif
