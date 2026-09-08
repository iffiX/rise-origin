# Running tests

What the test tree holds and which part to run for which change. How a test is shaped is in
[../design/test.md](../design/test.md).

## The tree

| Path | What it holds | How it runs |
| --- | --- | --- |
| `test/cxx/rise_origin/` | The C++ suite on googletest, 41 files plus `test_main.cpp`, mirroring the source tree: `device/data/` (array, vector, bvh, hash maps, soa, sov, sparse, mempool, morton, bitmask, buffer, value, list, spatial bin, array tree, atomic), `device/algorithm/` (copy, generate, random, reduce, scan, search, sort), `utils/math/` (vec, mat, quat, bound, color, coord, triangle), `utils/concurrency/` (thread pool, barrier, cpu block), `utils/serialization/`, and `conf/rs_test_conf.h`. | One `rise_origin_test` executable, built when `RISE_ORIGIN_BUILD_TEST` is on. The backend is `RISE_ORIGIN_TEST_DEVICE_BACKEND`. |
| `test/python/rsc/` | The characterization suite, mirroring `rise_origin/rsc/`: one directory per family (`entity/`, `essence/`, `record/`, `recorder/`, `resource/`, `signal/`, `controller/`, `simulation/`) plus `test_world.py`, `test_archive.py`, `test_file.py`, `test_copy.py`, `test_sharing.py`, `test_vector_view.py`, `test_utils.py` and the shared `_serialization_common.py`. | `pytest test/python/rsc`, about 2 s. |
| `test/python/core/` | `test_world_handle.py` and `test_world_session.py`, the scoped handle and the component walk. | `pytest test/python/core`, about 0.1 s. |
| `test/python/integration/` | `test_rise_origin_local.py`, `test_rise_origin_remote.py`, `test_rsc_edge_cases.py`, `test_failure_reporting.py`, `test_teardown_timing.py`. These start real worlds. | `pytest test/python/integration`. |
| `test/python/create/` | The create layer suite, mirroring the package: `data/`, `draft/`, `editor/`, `protocol/`, `algorithm/`, `modules/material`, `modules/nature`, `utils/`. 66 of the 92 Python test files live here. | `pytest test/python/create`, about 100 s. |
| `test/python/conftest.py` | The one shared fixture file. It synthesizes assets on disk per session (a cube mesh, a MagicaVoxel file, a two-link URDF) rather than committing binaries, so importer tests stay self-contained and readable. | |
| `test/googletest/` | Vendored googletest. | |

## Which part to run

- Changing C++, CUDA, the bindings or an RSC type: run `test/python/rsc`, `test/python/core` and
  `test/python/integration`.
- **Do not run `test/python/create` for engine, core, RSC or binding changes.** The create layer is
  pure Python procedural generation on torch. It does not exercise the engine core, so it cannot
  catch an engine regression, and it costs about 100 s per run, which is what makes the whole
  `test/python` tree blow past a two-minute timeout.
- Run `test/python/create` only when the change is in the create layer.
- Build the C++ suite only when the change is in `device/` or `utils/`, following the build rules in
  [build.md](build.md).
