# SubsetFromSelectionPlugin

SubsetFromSelectionPlugin creates point subsets from a ManiVault selection. The simple action and extended actions without copied children use ManiVault's native subset representation. The extended action can also copy aligned point children and intersect cluster children with the selection.

## Point data access

When child point data must be copied, the plugin uses the [ManiVault Studio Streamed Point Data library](https://github.com/sbvis/manivault-studio-streamed-point-data) and its `copyRows` API. Input rows are read through PointData's storage-neutral visitor API, so dense, sparse, and tiled sources are supported without using deprecated random-access extraction calls. Selection order is retained, and child point datasets with a row count that does not match the full input are skipped with a warning.

Copied child data is stored as a new dense point dataset because the current PointData `setData` interface consumes an in-memory vector. Streaming bounds the source-side read path, but the selected output values still need memory proportional to the selection size and number of dimensions. Native subset actions avoid this copy.

## Build

Build in a ManiVault development environment with CMake 3.22+, C++20, Qt 6 Widgets, WebEngineWidgets, and Concurrent, plus ManiVault Core, PointData, and ClusterData. CMake fetches the shared streaming library at a pinned commit unless the parent build already defines its target.

```powershell
cmake -S . -B build -DManiVault_INSTALL_DIR="C:/Path/To/ManiVault"
cmake --build build --config RelWithDebInfo
```

The CMake configuration also checks that plugin code does not call deprecated PointData extraction APIs. The formatting workflow checks tracked C++ source and header files with clang-format 18.

## Project layout

- `src/SubsetFromSelectionPlugin.cpp`: actions, transformation logic, streamed child data copies, and child remapping.
- `src/SubsetFromSelectionPlugin.h`: plugin interface and factory.
- `src/SubsetFromSelectionTransformationDialogs.h`: extended-mode options dialog.
- `cmake/StreamingApiLint.cmake`: configure-time guard against deprecated extraction calls.
- `PluginInfo.json`: ManiVault plugin metadata.

## License

This plugin is distributed under the GNU Lesser General Public License, version 3 or later. See [`LICENSE`](LICENSE).
