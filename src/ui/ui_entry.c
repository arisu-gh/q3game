// The engine enters a QVM at the first function of the first file, so this file holds only vmMain.
#include "../q3/q_shared.h"

int UI_Main( int command, int arg0, int arg1 );

Q_EXPORT intptr_t vmMain( int command, int arg0, int arg1 ) {
	return UI_Main( command, arg0, arg1 );
}
