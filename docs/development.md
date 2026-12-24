# Build and package

Grip Map is C++11 without exceptions, on the [NBT App SDK](https://github.com/NBTFoundry/sdk). It is a module that NBT Manager's `nbt-runner` loads, built the same way as [GarageBook](https://github.com/anonpug/GarageBook).

| Folder | What is in it |
| --- | --- |
| `src/core` | From the car's texts to g-forces, the checks, the session. No screen or disk |
| `src/store` | The settings, the checks' result and the all-time bests, in one small file |
| `src/ui` | What each page shows and does, and the drawing |
| `src/main.cpp`, `src/app` | The program and the phone's page |
| `tests`, `tools` | Tests with a simulated car, screenshots, icon and notices |

Put the SDK next to this repository, at the commit in `release/sdk.ref`, with its submodules. On Ubuntu 24.04:

```sh
sudo apt-get install g++ make python3 libx11-dev libegl-dev libgles-dev xvfb libegl-mesa0 libgl1-mesa-dri
git clone https://github.com/NBTFoundry/sdk ../sdk
git -C ../sdk checkout "$(cat release/sdk.ref)"
git -C ../sdk submodule update --init --recursive

make test                  # everything that runs on a desktop
make test-asan             # the same under AddressSanitizer and UBSan
make gallery               # the screens as pictures in build/gallery

make -C ../sdk toolchain   # once
make module                # build/nbt-gripmap.so, NBT Evo
make module QNX_CPU=x86    # build-x86/nbt-gripmap.so, original NBT
make module package APP_KEY=/path/to/your.key APP_SEQ=1
```

Raise `APP_SEQ` with every package you install, and keep the key out of the repository. After a change of the SDK or toolchain, run `make notice`.

## How the checks work

`src/core/meter.cpp`, class `Checker`. Over stretches of four seconds it adds up the forward reading and compares the sum with the change of speed. It takes each turn as a whole, from a few seconds before the GPS heading moves until it rests again, as the GPS can lag. Over that time it adds up the sideways reading divided by the speed and compares the sum with the change of the heading. A line through zero is fitted to at least six such pairs of both signs. Its slope is about 1 for m/s² and 9.8 for g, and its sign is the direction. A poor fit is not believed.

`tests/test_meter.cpp` runs this on a simulated car: both units, every combination of directions, 1 to 20 readings a second and a speed that lags by up to a second. `tests/trip.hpp` adds random half-hour trips through a town with hills, a crooked sensor and a GPS that lags by up to three seconds or drops out; no check may come out wrong there. On readings that have nothing to do with the drive it is wrong at most once in a hundred drives.

## Release

NBTFoundry's [community catalog](https://github.com/NBTFoundry/community-apps) builds and signs the released package from a commit of this repository. For a new version:

1. Set `release/version`, `CHANGELOG.md` and `release/notes/X.Y.Z.md`, and what `README.md` says was tried in a car.
2. With CI green on `main`, open a pull request there that sets `commit` and `version` in `apps/gripmap.json`. The build is `make -j"$(nproc)" module BUILD_DIR=build`, the payload `build/nbt-gripmap.so`.

`"assets": "legal"` puts the license notices in the package: the catalog refuses `--assets` in `release/package.args`, so `make package` gives it on the command line. Leave `"x86"` out until the app has run on an original NBT.
