# Project state

Updated 2027-01-01. Keep this short and current: replace old lines, do not add a log.

## Version

- 1.1.3 (release/version), merged to main.
- The NBTFoundry community catalog has 1.1.2. 1.1.3 is not submitted.

## Decisions

- Nothing is locked while the car moves.
- The dot goes the way you are pushed.
- The app works out units and signs from speed and GPS heading.

## Done

- 1.1.3: readings on hills, braking and launch times, driving time, stale values at start, split numbers, a second push on the menu entry.

## Known issues

- How fast the car sends g-forces, their unit and direction are not recorded from a car.
- The x86 build is not in the catalog entry.

## Test results

- CI on main passed (tests, memory-error checks, head-unit build) on 2027-01-01.
- Only version 0.2.1 has run in a car. Later versions and the cluster drawing are tested with simulated data only.

## Next steps

- Submit 1.1.3 to the catalog, if the owner approves.
- Run docs/car-test.md in a car.
