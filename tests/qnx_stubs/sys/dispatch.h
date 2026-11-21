#ifndef PQGATE_STUB_SYS_DISPATCH_H
#define PQGATE_STUB_SYS_DISPATCH_H

#define DISPATCH_FLAG_NOLOCK 1

typedef struct _dispatch dispatch_t;
typedef struct _dispatch_context dispatch_context_t;

dispatch_t *dispatch_create_channel(int chid, unsigned flags);
dispatch_context_t *dispatch_context_alloc(dispatch_t *dpp);
dispatch_context_t *dispatch_block(dispatch_context_t *ctp);
int dispatch_handler(dispatch_context_t *ctp);

#endif
