/* g_canvas.h of the EPSP's Pd shim (eps_pdshim): the little of Pd's canvas header the effect
 * externals use (sverb~, d50rev~). Not Pd's file. */
#ifndef EPS_PDSHIM_G_CANVAS_H
#define EPS_PDSHIM_G_CANVAS_H
#include "m_pd.h"
#ifdef __cplusplus
extern "C" {
#endif
void canvas_update_dsp(void);
/* the externals ask whether their right inlet is connected (canvas_getcurrent gives NULL in the
 * shim, so they take both inlets; the traverser finds no line) */
typedef struct _linetraverser {
    t_object *tr_ob, *tr_ob2;
    int tr_outno, tr_inno;
} t_linetraverser;
void linetraverser_start(t_linetraverser *t, t_canvas *x);
void *linetraverser_next(t_linetraverser *t);
#ifdef __cplusplus
}
#endif
#endif
