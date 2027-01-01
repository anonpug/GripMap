# tests: tests on a computer

`make test` runs everything; `make test-asan` adds memory checks.

## What to read

| Job | Read |
| --- | --- |
| Units, directions, lag, runs, bests | test_meter.cpp, drive.hpp, trip.hpp |
| Screens and knob actions | test_screens.cpp |
| Cluster drawing | test_cluster.cpp |
| Saved file | test_store.cpp, fake_disk.hpp |
| Text that does not fit | render_gallery.cpp |
| The real program and the package | test_app.py |

## Skip unless the job is about it

- check.hpp: the small test macros.
