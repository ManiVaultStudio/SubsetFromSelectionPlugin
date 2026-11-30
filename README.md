# SubsetFromSelectionPlugin

A ManiVault transformation plugin that creates a point dataset from the selected points of an input dataset. It provides simple and extended modes; both begin with the point selection, and the implementation copies compatible point and cluster children while remapping their rows/indices to the subset.

## Behavior and limits

The transformation is offered for point datasets. The output contains the selected point rows and corresponding dimension names. Child point datasets are subset to the same indices, and child cluster memberships are intersected with the selection and reindexed for the output. This preserves useful hierarchy relationships when the children align with the parent point ordering; inspect the implementation before applying it to unusual or mismatched child data.

## Follow the implementation

- [`src/SubsetFromSelectionPlugin.cpp`](src/SubsetFromSelectionPlugin.cpp): simple/extended trigger actions and output construction.
- [`src/SubsetFromSelectionPlugin.h`](src/SubsetFromSelectionPlugin.h): plugin type and transformation interface.
- [`src/SubsetFromSelectionTransformationDialogs.h`](src/SubsetFromSelectionTransformationDialogs.h): mode-specific dialog.
- [`CMakeLists.txt`](CMakeLists.txt): target and dependencies.

## Build

Build with CMake 3.22+ in a ManiVault development environment with Qt 6 Widgets, WebEngineWidgets, and Concurrent, plus ManiVault Core, PointData, and ClusterData. The target requests C++20.

```powershell
cmake -S . -B build -DManiVault_INSTALL_DIR="C:/Path/To/ManiVault"
cmake --build build --config Release
```
