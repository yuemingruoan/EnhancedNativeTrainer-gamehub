# Enhanced Native Trainer (GameHub Native Edition)

- **Package ID:** `com.gamehub.gtav.ent`
- **Version:** `1.0.0`
- **Target Game:** Grand Theft Auto V Legacy (`steam:271590`, Windows x64)
- **License:** GPL-2.0 (see `LICENSE.md`, preserved from upstream [GTAV-EnhancedNativeTrainer](https://github.com/FIying-Scotsman/GTAV-EnhancedNativeTrainer))

## Architecture

This package ports Enhanced Native Trainer directly onto the **GameHub Standard Native Mod Runtime ABI v1** (`gh_mod_api.h`):

- **Binary:** `ENT.ghmod.dll` (x64, static CRT `/MT`, zero `ScriptHookV.dll` and zero `VCRUNTIME140.dll`/`MSVCP140.dll` imports).
- **Exports:** Strictly `gh_mod_init` and `gh_mod_shutdown` (script and keyboard registration moved out of `DllMain`).
- **Host Services Consumed:**
  - `gamehub.script_fiber` v1 (`register_script`, `unregister_script`, `wait_ms`, `native_begin`, `native_push_u64`, `native_call`, `get_global_ptr`, `world_get_*`, `get_entity_base_address`, `get_game_build`)
  - `gamehub.input` v1 (`register_key_callback`, `unregister_key_callback`)
  - `gamehub.render` v1 (`register_present_callback`, `unregister_present_callback`, `create_texture`, `draw_texture`)
- **Standard Manifest Interfaces:**
  - `gamehub.plugin`: `ENT.ghmod.dll` (`kind: "native"`)
  - `gamehub.writeback`: `ent-config.xml`, `ent-db.db`, `ent.log` under `game_dir`

## Default Controls

- `F4`: Toggle trainer menu
- `Numpad 8 / 2 / 4 / 6`: Navigate menu
- `Numpad 5`: Select
- `Numpad 0` / `Backspace`: Back

## Build & Pack

```powershell
MSBuild EnhancedNativeTrainer\EnhancedNativeTrainer.vcxproj /t:Rebuild /p:Configuration=Release /p:Platform=x64 /p:PlatformToolset=v143 /m:32 /p:CL_MPCount=32
node ..\..\mod-sdk\Mod-SDK\bin\gh-mod.mjs validate .
node ..\..\mod-sdk\Mod-SDK\bin\gh-mod.mjs pack .
```
