# Dino Forest

A game for Unreal Engine 5.9. You are a small feathered dinosaur in a prehistoric forest. Your chicks wait in a nest 12 metres up a giant tree.

Find 10 beetles and feed them to the chicks. Five of the beetles ride on a Brachiosaurus. You can climb up its legs as it walks and glide back to the trees. Bring the beetles home one at a time or all at once.

Listen for a pterosaur when you're carrying food. Hide under a fern, behind a tree or beside a giant, or jump sideways as it dives. If it knocks a beetle loose, you can catch it again nearby. There's no time limit. The game saves your fastest round on your computer.

The game is still in development.

## Controls

| Key | What it does |
|---|---|
| W, A, S, D and mouse | Move and look |
| V or click the right stick | Switch between first and third person. You can also choose Camera in the pause menu |
| Shift | Sprint |
| Space | Jump. In the air, hold it to glide and press it to beat your wings |
| C | Let go while climbing |
| E or right mouse button | Show where the beetles are |
| R | Restart |
| Esc or P | Pause, free the mouse, change settings or quit |

## Build from source

Install Git and [Unreal Engine 5.9](https://www.unrealengine.com/download). The repository includes the level, models, textures and sounds. You don't need Blender, Git LFS or third-party plugins.

```sh
git clone https://github.com/imjenseits/DinoForest.git
cd DinoForest
```

Follow the section for your computer. Run the commands from the folder containing `DinoForest.uproject`. Adjust `UE` to the folder that contains `Engine`. The first build can take a while as Unreal compiles shaders.

### Windows (PowerShell)

Install Visual Studio 2022 (17.14 or later) with **Game development with C++**, the MSVC v143 x64 tools and Windows SDK 10.0.22621.0 or later.

```powershell
$UE = "C:\Program Files\Epic Games\UE_5.9"
& "$UE\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$PWD\DinoForest.uproject" -platform=Win64 -clientconfig=Shipping -build -cook -stage -pak -unattended -nop4 -utf8output
```

Run `Saved\StagedBuilds\Windows\DinoForest.exe`.

### macOS (Terminal)

Install Xcode, open it once and finish setup. Install the Metal Toolchain in **Xcode → Settings → Components** if it's missing.

```sh
UE="/Users/Shared/Epic Games/UE_5.9"
"$UE/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun -project="$PWD/DinoForest.uproject" -platform=Mac -clientconfig=Shipping -build -cook -stage -pak -unattended -nop4 -utf8output
```

Open `Saved/StagedBuilds/Mac/DinoForest-Mac-Shipping.app`.

### Linux (x86-64, Bash)

Use [Unreal Engine for Linux](https://www.unrealengine.com/linux) and a Vulkan driver that supports Shader Model 6. Epic recommends Ubuntu 22.04 or Rocky Linux 8 and the [v26 native toolchain (Clang 20.1.8)](https://dev.epicgames.com/documentation/en-us/unreal-engine/linux-development-requirements-for-unreal-engine). If you build Unreal from source, its `Setup.sh` downloads that toolchain. Finish building the editor first.

```sh
UE="$HOME/UE_5.9"
"$UE/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun -project="$PWD/DinoForest.uproject" -platform=Linux -clientconfig=Shipping -build -cook -stage -pak -unattended -nop4 -utf8output
```

Run `bash Saved/StagedBuilds/Linux/DinoForest.sh`.

Keep the whole platform folder together if you move the game. To play in the editor instead, open `DinoForest.uproject`, allow Unreal to compile the C++ modules, open `Content/Forest/Lvl_DinoForest` and press **Play**.

**Tested on:** macOS with an M4 Pro. Windows and Linux builds are unverified.

## How it was made

- The game is written in C++ for Unreal Engine 5.9. Movement, climbing, gliding and the walking dinosaurs are our own code on top of Unreal's character movement and physics.
- Python scripts in Blender build the dinosaurs, trees and landscape, and place everything in the world.
- Ferns, rocks, fir twigs and ground textures are free scans and photographs. The jungle and the dinosaur calls are made from real recordings.
- imjenseits directs and tests the game. AI coding agents write the code and the scripts.

## What is in this repository

| Folder | Content |
|---|---|
| `Source` | The C++ code |
| `Content` | The world, models, textures, materials and sounds |
| `Config` | Project settings, graphics levels and input |
| `Build` | Files for the Mac app |

The Blender scripts are not included.

## Licence

The code and our own models, textures and sounds are under the [MIT licence](LICENSE). [CREDITS.md](CREDITS.md) lists the material by others. Unreal Engine is not part of this repository and has its own licence from Epic Games.
