#include "../../../apps/deskbar/VerseDeskbarPlacement.h"

#include <assert.h>


static void
Check(float x, float y, bool vertical, bool left, bool top, bool expanded)
{
	VerseDeskbarPlacement placement;
	// A non-zero screen origin checks that targets are in screen coordinates.
	assert(verse_deskbar_placement(x + 100, y + 50, 100, 50, 1100, 850,
		placement));
	assert(placement.vertical == vertical);
	assert(placement.left == left);
	assert(placement.top == top);
	assert(placement.expanded == expanded);
}


int
main()
{
	Check(0, 50, true, true, true, false);
	Check(1000, 50, true, false, true, false);
	Check(0, 750, true, true, false, false);
	Check(1000, 750, true, false, false, false);
	Check(50, 0, false, true, true, false);
	Check(950, 0, false, false, true, false);
	Check(50, 800, false, true, false, false);
	Check(950, 800, false, false, false, false);
	Check(0, 400, true, true, true, true);
	Check(1000, 400, true, false, true, true);
	Check(500, 0, false, true, true, true);
	Check(500, 800, false, true, false, true);
	Check(0, 0, false, true, true, false);

	VerseDeskbarPlacement placement;
	assert(!verse_deskbar_placement(600, 450, 100, 50, 1100, 850,
		placement));
	assert(!verse_deskbar_placement(99, 50, 100, 50, 1100, 850,
		placement));
	assert(!verse_deskbar_placement(0, 0, 0, 0, 0, 800, placement));
}
