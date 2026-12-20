<!-- coderabbit-ai-generated:v1 -->

<!-- coderabbit-ai-generated:v1 -->

<!-- coderabbit-ai-generated-section:v1:66ab060f26c7203f8ed9dc91d66dd98c028b50553f40eaa4f1a37f2f1d26e61e -->

<!-- coderabbit-ai-generated:v1 -->

<!-- coderabbit-ai-generated-section:v1:91b14429785f5d2313676243d7d16e1fa21a1347d239a604376110f95e622777 -->

# Maze Studio

Created by [Idontlikeurmom](https://github.com/Idontlikeurmom).

A small Windows maze creator rendered with Direct3D 12.

<!-- /coderabbit-ai-generated:v1 -->

Generate a random maze, edit its walls, and explore it from above. Every maze starts with coins, an exploring slime, and a blue exit. The slime searches for coins first, then creates a fresh maze when it reaches the exit.

## Build and run

You need Windows 10 or 11, a Direct3D 12 capable graphics driver, CMake 3.20 or newer, and Visual Studio 2022 with the Desktop development with C++ workload and Windows SDK. From a developer command prompt in this directory:

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
.\build\Release\MazeStudio.exe
```

Keep the `models` folder beside `MazeStudio.exe`. CMake copies it there automatically. If you downloaded the portable ZIP, extract the entire ZIP before starting the app.

## Controls

- **Generate new maze** creates a fresh random maze and places 12 coins.
- Select **Build** or **Break**, then left-click the maze to edit a wall. The outer border, the start, the exit, and the slime's current path tile stay intact. Building on a coin removes it.
- Select **Place coin**, then click an empty corridor tile. The slime goes after placed coins as it discovers them.
- **Pause** stops the slime so you can edit. **Reset memory** clears its map and learned direction preferences and returns it to the start of the current maze. Coins you already collected stay collected.
- **Right-drag** to orbit, **mouse wheel** to zoom, and **W/A/S/D** to move the camera.
- **Reset view** returns the camera to its initial position.

## Slime AI

The slime discovers neighboring tiles, records explored passages, and plans through the area it knows. It seeks reachable coins, explores unknown passages, then heads for the exit. If edits cut off all routes, break a wall to let it continue. The **Slime Console** shows activity such as its goal, coin pickups, blocked routes, and escapes.

The bundled [TinyStories 260K checkpoint](https://huggingface.co/karpathy/tinyllamas/tree/0bd21da7698eaf29a0d7de3992de8a46ef624add/stories260K) was pretrained on English stories. The app runs inference at startup and scores four fixed English directions for each goal. Those scores help choose among equally short routes together with what the slime learns as it moves. The model does not see the full maze or generate unrestricted text. There are no network calls or internet tools. The map resets on a new maze; learned direction preferences persist within the session until reset. Neither is saved to disk.

The checkpoint is distributed under MIT. The inference code is adapted from [llama2.c](https://github.com/karpathy/llama2.c/tree/350e04fe35433e6d2941dce5a1f53308f87058eb). See `models/LICENSE-MIT.txt`.

## Maze logic tests

```powershell
cmake -S . -B build -A x64 -DBUILD_TESTING=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

<!-- /coderabbit-ai-generated:v1 -->
