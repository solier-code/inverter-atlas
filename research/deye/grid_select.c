/* Independently authored reconstruction of the grid-standard selection
 * decision in the Deye SG12KLP3 (3-phase LV) main controller.
 *
 * Scope: the accept / dispatch / no-change decision only. The routine (word
 * address 0x09629F in the V200x-1175 image) reads a requested standard id,
 * compares it with the currently applied id, and decides whether to re-apply
 * a profile. The per-profile threshold tables it then writes are NOT encoded
 * here; those values are vendor data and are kept private, as the project
 * keeps protected field values out of the public tree.
 *
 * Observed decision (see research/deye/README.md), all word addresses:
 *   - If requested == current and no re-init guard is set, do nothing.
 *   - Otherwise store current := requested, then dispatch the matching
 *     profile initializer when requested <= 0x23 (0..35). A requested id of
 *     0x24 or above is out of range: the id is still stored but no profile
 *     is applied (no dispatch, the "loaded" flag is not set).
 *
 *   grid_select --vectors   print the decision for a range of inputs
 */
#include <stdio.h>
#include <string.h>

enum { GRID_MAX_ID = 0x23 };          /* highest id that dispatches a profile */

typedef enum { NO_CHANGE, DISPATCH, OUT_OF_RANGE } Outcome;

typedef struct {
    Outcome outcome;
    int applied_id;                   /* value left in the "current id" word */
} GridDecision;

/* force_reinit models the firmware's re-init guard: when the applied profile
 * is marked stale (an 0xFFFF sentinel in a guard word) the routine re-applies
 * even if the id is unchanged. The exact guard words are unresolved, so the
 * caller supplies this as a boolean; with it clear the equal-id case is a
 * no-op, which is the behavior verified against the image. */
GridDecision grid_select(int requested, int current, int force_reinit) {
    GridDecision d;
    if (requested == current && !force_reinit) {
        d.outcome = NO_CHANGE;
        d.applied_id = current;
        return d;
    }
    d.applied_id = requested;                     /* current := requested */
    d.outcome = requested <= GRID_MAX_ID ? DISPATCH : OUT_OF_RANGE;
    return d;
}

static const char *name(Outcome o) {
    return o == NO_CHANGE ? "no change" : o == DISPATCH ? "apply profile" : "out of range";
}

int main(int argc, char **argv) {
    if (argc != 2 || strcmp(argv[1], "--vectors") != 0) {
        fprintf(stderr, "usage: %s --vectors\n", argv[0]);
        return 2;
    }
    puts("Deye SG12KLP3 grid-standard selection (reconstructed decision)");
    puts("requested current force -> outcome          applied");
    struct { int req, cur, force; } cases[] = {
        {0,0xEE,0}, {9,0xEE,0}, {0x23,0xEE,0}, {0x24,0xEE,0}, {0xFF,0xEE,0},
        {9,9,0}, {9,9,1}, {0x23,0x23,0}, {0x24,0x24,0},
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        GridDecision d = grid_select(cases[i].req, cases[i].cur, cases[i].force);
        printf("%9d %7d %5d -> %-15s %d\n",
               cases[i].req, cases[i].cur, cases[i].force, name(d.outcome), d.applied_id);
    }
    return 0;
}
