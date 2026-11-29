/* Verse OS Deskbar drop target calculation. */
#ifndef VERSE_DESKBAR_PLACEMENT_H
#define VERSE_DESKBAR_PLACEMENT_H


struct VerseDeskbarPlacement {
	bool vertical;
	bool left;
	bool top;
	bool expanded;
};


// Coordinates are in screen space. Only drops near a screen edge are accepted.
static inline bool
verse_deskbar_placement(float x, float y, float left, float top, float right,
	float bottom, VerseDeskbarPlacement& placement)
{
	float width = right - left;
	float height = bottom - top;
	if (width <= 0 || height <= 0 || x < left || x > right || y < top
		|| y > bottom) {
		return false;
	}

	float edgeSize = (width < height ? width : height) * 0.08f;
	if (edgeSize < 24)
		edgeSize = 24;
	float dx = x - left < right - x ? x - left : right - x;
	float dy = y - top < bottom - y ? y - top : bottom - y;
	if (dx > edgeSize && dy > edgeSize)
		return false;

	placement.left = x - left <= right - x;
	placement.top = y - top <= bottom - y;
	placement.vertical = dx < dy;
	if (placement.vertical) {
		placement.expanded = y > top + height / 4
			&& y < bottom - height / 4;
		if (placement.expanded)
			placement.top = true;
	} else {
		placement.expanded = x > left + width / 4
			&& x < right - width / 4;
		if (placement.expanded)
			placement.left = true;
	}
	return true;
}


#endif // VERSE_DESKBAR_PLACEMENT_H
