# Grip Map

A live g-force circle on the BMW screen, run by NBT Manager, with bests, sessions,
a phone page and an optional cluster or head-up drawing.
C++11 without exceptions, on the NBT App SDK. A module for NBT Evo and original NBT.

## Where to go

Read PROJECT_STATE.md for where things stand, then the folder's CONTEXT.md.

| Job | Folder |
| --- | --- |
| Change a screen, a button or a color | src |
| Change the g-force math or the sensor checks | src (src/core) |
| Change what is saved | src (src/store) |
| Fix a bug | src, then tests |
| Build it, or test it in a car | docs |
| Prepare a new version | release |
| Redraw the icon or update notices | tools |

## Leave alone

- legal: its files go into the app package. Add nothing else there.
- LICENSES, LICENSE: license texts.
- build folders: made by the build.

## Rules

- BMW Orange is the default accent color. No pastel colors.
- Never lock a control because the car is moving.
- Never commit keys, a VIN or private data.
- Run `make test` after a code change.
