#ifndef RFK_DX_SERVICES_H
#define RFK_DX_SERVICES_H
#include "dx_view.h"
#include "dx_actor.h"

void dx_services_start(void);
byte dx_tick_fraction(void);
void dx_actor_snapshot(DXActorsIn *out);
#pragma compile("dx_services.c")
#endif
