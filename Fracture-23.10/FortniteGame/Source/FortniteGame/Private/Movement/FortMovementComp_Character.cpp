#include "pch.h"
#include "Shared.h"

INIT_POSTLOAD(UFortMovementComp_Character);

/*
* 32.11 hooked ServerMove_PerformMovement (0x6DE05DC) to push the client's movement mode extension (MME)
* runtime data on the server. 23.10 has no movement mode extensions, the stock server move is used as is.
*/
void UFortMovementComp_Character__PostLoad()
{
}
