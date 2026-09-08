# Building

The build directory is `cmake-build-release` under the repository root. The primary target is
`rise_origin_python_core`, the nanobind module that links `rise_origin_core`.

```
cmake --build cmake-build-release --target rise_origin_python_core
```

The backend is chosen at configure time with `-DRISE_ORIGIN_BACKEND=cuda` or `cpu`. Under `cpu` the
`.cu` files compile as plain C++. The VR and MCP components are behind
`RISE_ORIGIN_BUILD_CORE_WITH_VR` and `RISE_ORIGIN_BUILD_CORE_WITH_MCP`, both on by default.

## Rules that are not optional

- **Use the same ninja the IDE uses.** If the repository is opened in CLion and its bundled ninja is
  present, build with that binary by its full path, or let the user build in the IDE. Never run the
  `ninja` on `PATH` against `cmake-build-release` when a CLion ninja also builds it. The two write
  incompatible build logs, and alternating between them forces full rebuilds.
- **Check the CPU before starting a build.** Another agent may be compiling on the same machine. Run
  `top -bn1 | head -3` and start only when it reads under 90 percent. Poll it in a background loop
  until it reads under 90 percent twice in a row.
- **One build or one world per command, never chained.** Two nvcc builds plus a chain of worlds
  once pushed the machine into out-of-memory and killed a whole session. Each heavy job is its own
  command.
- **A full rebuild costs about 5 minutes, so never fire one off casually.** Build the narrowest
  target that answers the question, build it once, and do not re-run an equivalent build to double
  check. Compiling one `.o` is the right move when the question is only whether new code compiles.
  Build the library or the full target only when linking or running is the next step.

## Finding CLion's ninja

```
find "$(dirname "$(command -v clion 2>/dev/null || echo /nonexistent)")/.." \
     -name ninja -type f 2>/dev/null | head -1
```

No result means CLion is not installed and the `PATH` ninja is the only one touching the directory.
