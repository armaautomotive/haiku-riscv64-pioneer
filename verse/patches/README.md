# Verse OS patches

`0001-deskbar-logo-grip-placement.patch` adds a small dotted grip at the outer
end of the Deskbar logo. Drag it to a screen corner for a compact Deskbar, or
to the middle of an edge for an expanded Deskbar. Releasing away from an edge
leaves the current placement unchanged. The existing tray grip still works.
The orientation of a corner placement follows the nearest edge.

The patch was made against repository revision
`3ee2c5df5c7cb999b6b4263e794b6dd2b5c53b8f`. From a clean Haiku source tree,
check and apply it with:

```sh
git apply --check /path/to/0001-deskbar-logo-grip-placement.patch
git apply /path/to/0001-deskbar-logo-grip-placement.patch
```

The patch is already applied in this Verse OS checkout. When updating from
Haiku, reapply it to the updated source and resolve any upstream changes in
the affected Deskbar files. After editing the implementation, regenerate the
patch from the base revision so the patch and the source stay in sync.

The placement calculation can be checked without running Haiku:

```sh
c++ -std=c++11 -Wall -Wextra -Werror \
  src/tests/apps/deskbar/VerseDeskbarPlacementTest.cpp -o /tmp/verse-placement-test
/tmp/verse-placement-test
```
