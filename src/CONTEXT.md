# src: the app's code

| Folder | What is in it |
| --- | --- |
| core | From car data to g-forces, checks, clock, cluster drawing |
| store | Settings, check results, bests and sessions in one file |
| ui | What each page shows and does, and the drawing |
| app, main.cpp | The program, phone page, cluster, screen refresh |

## What to read

| Job | Read |
| --- | --- |
| G-forces, units, directions, sensor check | core/meter.hpp, then core/meter.cpp |
| Pages and knob actions | ui/screens.cpp, ui/view.hpp |
| Layout and colors | ui/paint.cpp |
| Cluster or head-up drawing | core/cluster.cpp, app/cluster.cpp |
| Saved settings and bests | store/memory.hpp |
| Date and time | core/stamp.cpp |
| Standing still | core/standstill.hpp |
| Phone page | app/phone.cpp |

## Skip unless the job is about it

- store/disk.cpp: plain file operations.
- app/lost_link.hpp, app/repaint.hpp: small fixes for SDK behavior.

## Careful

- Which way the dot moves is set by kRightTurnGoes and kSpeedingUpGoes in core/meter.hpp.
- A speed or clock counts only once a new sequence number arrives.
- The debug log may hold the GPS heading, never a position.
