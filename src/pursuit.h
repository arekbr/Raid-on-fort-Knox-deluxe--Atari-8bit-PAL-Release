// Each decision takes a cell and heading. A negative choice leaves the turn
// to the normal corridor rules in logic.c.

#ifndef RFK_PURSUIT_H
#define RFK_PURSUIT_H

extern char *pursuit_platform_mem(void);

extern char guard_index, guard_heading;
extern unsigned guard_cell;
extern signed char guard_choice;

#define PURSUIT_START (1 * 22 + 19)

void pursuit_level(void);
void pursuit_service(void);
void pursuit_decide(void);

#pragma compile("pursuit.c")
#endif
