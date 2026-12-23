# Three crashes: baked prop lighting overwrites shaderapidx9 while loading, and two access violations when quitting

**Version:** v1.3.0 BETA, build 1079 (Nov 29 2026). The same code is still in the newest `Client.dll` on the `angel` branch (94665ac).

## 1. Quitting from the main menu

### What happens
Quitting the game often ends in an access violation (0xC0000005) at `materialsystem.dll+0x2ab06`, or at a random address / "unknown module". An R6025 "pure virtual function call" dialog may have the same cause, but I have not confirmed that.

### Cause
1. The ImGui material system backend in `Client.dll` creates the procedural texture `imgui_font` and calls `SetTextureRegenerator()` with a `DearImGuiFontTextureRegenerator`, whose vtable is in `Client.dll`.
2. On shutdown only the material `imgui_font_mat` is released. The regenerator stays attached to the texture.
3. `Client.dll` is unloaded.
4. `materialsystem.dll` then destroys its textures and calls `Release()` on the regenerator, through a vtable that is no longer mapped.

Debugger log:
```
unload server.dll
unload client.dll
ACCESS VIOLATION at materialsystem.dll+2ab06, read address 5944e9c8
  materialsystem.dll+2bcde  (CTexture destructor)
  materialsystem.dll+27cc4
  materialsystem.dll+3d123
  materialsystem.dll+e034
  launcher.dll+992d
```

### Suggested fix
In the function that releases the font material (names are guesses, I only have the binary):
```cpp
ITexture *pFontTexture = materials->FindTexture( "imgui_font", TEXTURE_GROUP_OTHER, false );
if ( pFontTexture && !pFontTexture->IsError() )
	pFontTexture->SetTextureRegenerator( NULL ); // calls Release() while Client.dll is still loaded
```

## 2. Quitting from a map

### What happens
On map `pdb` (started with `map pdb`), closing the game crashed at `Client.dll+0x2dd6a3` (null read) in 3 of 3 runs.

### Cause
A `VideoPanel` is still playing. The engine's VGUI shutdown deletes it after `Client.dll` has already set its `materials` pointer to NULL, and the panel's cleanup function calls `materials->` without a check.

A null check alone is not enough. It leaves the Bink video open, and its thread then crashes in the unloaded `binkw32.dll` (3 of 3 runs).

### Suggested fix
Stop every playing `VideoPanel` at the start of the client's `Shutdown()`, while `materials` is still valid, and add the null check for the later destructor call.

## 3. Loading a map while the graphics device is lost

### What happens
The game sometimes dies while a map or a save is loading, with an access violation at `shaderapidx9.dll+0x1f10b`. I have also seen `shaderapidx9.dll+0x19c39`, which fits the same cause, but I did not trace that one.

### Cause
1. The game starts in exclusive full screen. If another window takes the focus, the Direct3D device is lost.
2. `CColorMeshData::CreateResource` (`engine.dll+0x127c60`) locks a vertex buffer ("Lighting Verts") for the baked lighting of static props. While the device is lost, `LockMesh` in `shaderapidx9.dll` does not lock anything. It returns pointers to a small static scratch area (`shaderapidx9.dll+0x160ce0`).
3. The engine keeps that pointer without checking it. The loader thread then copies the whole lighting data there (`memcpy` call at `engine.dll+0x129ef5`).
4. This overwrites the static objects behind the scratch area, including the vtable pointer of the mesh manager at `shaderapidx9.dll+0x160e68`. The next mesh call crashes.

Hardware write breakpoint on that vtable pointer:
```
WRITE value ff0a0a05 by engine.dll+2802dc (memcpy), loader thread
  engine.dll+129efa
  engine.dll+129f70
  filesystem_stdio.dll+e5ec
UNHANDLED ACCESS VIOLATION at shaderapidx9.dll+1f10b, read address ff0a0a21 (main thread)
```
`ff0a0a05` is one of the vertex colours.

### Steps to reproduce
Start the game in full screen, minimise it during the first seconds, and let a save load in the background.

### Suggested fix
Do not keep the pointer when the lock failed (names are from memory of the public SDK, I only have the binary):
```cpp
if ( meshBuilder.m_ActualVertexSize == 0 )
	m_bHasInvalidVB = true; // skip the copy in the async callback
```
Without the engine source, the `memcpy` call can be redirected to a function that skips the copy when the destination is inside `shaderapidx9.dll`. The plugin does that.

## Test
I tested both quitting fixes from a small server plugin, under a debugger:

| Quit from | Without the fixes | With the fixes |
|---|---|---|
| Main menu | 2 of 2 crashed | 2 of 2 exited with code 0 |
| Map `pdb` | 3 of 3 crashed | 3 of 3 exited with code 0 |

For the loading crash, I minimised the game during start-up and loaded a save, once each way. Without the fix it crashed after 13 seconds. With the fix it kept running, and the log showed the stopped copies. If the game was minimised in those first seconds, the picture stayed black after switching back. That is a separate problem, which the fix does not solve.

The plugin also replaces the final `ExitProcess` call with `TerminateProcess` because of the freeze below. Both quitting crashes happen earlier than that call. The three "without" runs on `pdb` already had the fix for problem 1 active.

## Possibly related: freeze on exit
One run without the plugin froze instead: a static destructor in `Client.dll` (`Client.dll+0x37591d`) was waiting in `CThreadFastMutex::Lock` called from `materialsystem.dll+0x2356b`, with no other thread left in the process.
