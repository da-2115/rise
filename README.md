# rise
Rise - A Machine Learning and Deep Learning framework for the T# programming language.

## Experimental Rise Plot

Requires the patched T# runtime and a desktop OpenGL 2.1 environment. Build T# using its usual CMake/ANTLR setup, then copy the new executable into the Rise root (or invoke it by absolute path). From the Rise root:

```sh
cmake -S native -B native/build -DCMAKE_BUILD_TYPE=Release
cmake --build native/build --config Release
```

Windows: use `./tsharp.exe` instead. GLFW is fetched at configure time; Linux may need X11/Wayland and OpenGL development packages. Run from the Rise root so the module imports and `rise_native.native` resolve. The unusual shared-library suffix is intentional and works with the platform loaders. The window blocks until closed; scroll to zoom, drag a surface to rotate, Escape to close. Run GUI calls on the main thread. Surface z values are row-major (y outer, x inner). This initial renderer has no numeric ticks, axis labels, live updates or export yet. It uses GLFW/OpenGL directly rather than ImPlot. Only load trusted native libraries: they execute arbitrary native code with the process's privileges.

## Plotting update
Rebuild the native backend with `cmake -S native -B native/build -DCMAKE_BUILD_TYPE=Release` and `cmake --build native/build -j`. Use the existing native-extension-enabled T# executable. Run from the Rise root.

- `examples/line_plot.tsharp`: labelled axes, ticks, grid and single-series legend.
- `examples/scatter_plot.tsharp`: scatter points.
- `examples/surface_plot.tsharp`: rotatable surface, floor grid, numeric axis scales and colour bar. `colormap("viridis")` (approximation), `colormap("coolwarm")`, or `colormap("gray")`.
- `examples/xor_live.tsharp`: updates during training every 100 epochs. `update(x,y)` receives complete history; `finish()` keeps the final window open. Closing the window stops plotting, not training. Only one live window is supported; call from the main thread. The GUI processes events at update calls, not continuously between them.
- `xlabel`, `ylabel`, `zlabel`, `legend`, `grid(bool)` configure plots before showing. Labels use a compact ASCII bitmap font. Surface axis scales are displayed in the footer rather than attached to the rotating axes.

## Experimental numerical and heatmap update

`rise.Matrix` provides row-major double matrices with checked shape, indexing,
flatten, sum, mean, transpose, reshape, matmul, add, subtract and element-wise
multiply. Run `./tsharp examples/matrix_demo.tsharp`; expected output values:
58, 64, 139, 154, 6, 3.5 (one per line).

`rise.Heatmap` uses the same x/y/z buffer format as Surface. Values are row-major;
coordinates label equally sized cells (not physical spacing). At least two rows
and columns are required. Rebuild the native library and run
`./tsharp examples/heatmap_demo.tsharp`.

These additions are experimental and have not been executed on macOS.

### Smooth plotting text and matrix broadcasting preview
Install FreeType before configuring the native backend (`brew install freetype` on macOS). CMake uses Freetype::Freetype. The renderer uses system fonts, with an optional RISE_FONT environment variable pointing to a font file. ASCII labels are supported. Retina logical sizing and multisampling are enabled where supported. Existing native ABI is unchanged.

Matrix now supports broadcastAdd, broadcastMultiply (singleton dimensions), scale, min and max. Run examples/broadcast_demo.tsharp; expected output: 11, 36, 11, 36, 141. Generic Tensor and automatic differentiation are unchanged. This preview has not been compiled or run on macOS.

## Scalar autograd preview

`rise.Tape` records scalar operations using integer node IDs. `backward(output)`
clears previous gradients and accumulates contributions from all paths in reverse
creation order. Rebuild the graph with `reset()` each training iteration; old IDs
are invalid after reset. All operands must belong to the same tape. ReLU uses
zero derivative at zero. This is not tensor autograd and does not yet integrate
with Dense. `rise.SGD` and `rise.Adam` return updated parameter arrays; retain
one Adam instance across steps and keep parameter order fixed.

Run `./tsharp examples/autograd_demo.tsharp` (36, 24, 36, 12) and
`./tsharp examples/adam_demo.tsharp` (approximately 3). No native rebuild needed
if the previous plotting backend is already built. These examples are intended
as regression checks; this preview has not been executed with T#.

### Sequential autograd preview
Run `./tsharp examples/xor_autograd.tsharp` for a headless convergence check, or `./tsharp examples/xor_autograd_plot.tsharp` for loss and prediction heatmap windows. Sequential supports dense layers, sigmoid, tanh, ReLU, full-batch MSE/BCE, Adam and SGD. Inputs and targets are flattened row-major batches. Each fit call resets optimizer state and loss history but retains learned parameters. This uses scalar tape nodes, not a native tensor-level differentiation engine. Plot windows open after training. No native rebuild is needed.
