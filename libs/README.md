# Third-Party Dependencies (`libs/`)

Per **MCG v1.0 §11.3**, all fetched dependencies are pinned strictly to immutable release tags (never `main`/`master`) via `cmake/dependencies.cmake`. Heavy system dependencies (`wxWidgets 3.4`, `FreeType`, `HarfBuzz`) are discovered via `find_package` / `pkg-config` / `vcpkg`.
