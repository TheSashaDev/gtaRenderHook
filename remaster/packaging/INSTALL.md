# GTA San Andreas Remaster (non-commercial)

This is a code-and-build-products drop for a **legal PC GTA San Andreas 1.0 US installation**. It is not a game distribution. It contains no Rockstar files: no `gta_sa.exe`, IMG/DAT/IPL/IDE/COL/DFF/TXD files, scripts, audio, textures, or extracted map data.

## Install

1. Close the game and make a backup of the game directory.
2. Copy the contents of this package into the game root. Keep the `shaders/`, `plugins/`, `remaster/`, and `tools/` directories together.
3. Install an ASI loader separately if you do not already have one. Ultimate ASI Loader is MIT-licensed, but this package intentionally does **not** redistribute its proxy DLL. For GTA SA 1.0 US, its usual proxy name is `dinput8.dll`; `vorbisFile.dll` is an alternative supported Win32 name. Follow the loader's own release instructions and license notice.
4. Start the game. The render hook is `gta_sa_render_hook.asi`; the 64-bit helper is `gta_sa_render_driver.exe`. The ASI loader searches `plugins/` (and also supports `scripts/` and the game root). All plugin INI files are beside their ASI in `plugins/`: `remaster_anim.ini`, `entity-culling.ini`, `telemetry.ini`, and `lodfix.ini`.
5. Edit the files in `remaster/` only after the first launch. The shipped INI files are conservative defaults.

The render driver compiles/loads the files in `shaders/` at runtime. Do not rename that directory. `glslangValidator.exe` is a mandatory build/runtime product, not a Rockstar file; the release gate rejects packages without it.

## Offline tools

`tools/` contains the repository-owned Python packages: `sapipe` (including `satxd`), `satools`, `satex`, `samesh`, `saseams`, `saanim`, `saperf`, and `sahlod`; `saproc` is included when available. They read assets from a game directory supplied by the user and write generated data to a separate output directory; they do not modify the game directory or ship its contents.

From PowerShell:

```powershell
.\\tools\\run_pipeline.ps1 -GameDir 'C:\\Games\\GTA San Andreas' -OutDir '.\\remaster-generated'
```

From `cmd.exe`:

```bat
tools\\run_pipeline.bat "C:\\Games\\GTA San Andreas" ".\\remaster-generated"
```

The wrappers create a local Python virtual environment and install `numpy` and `Pillow`. Network access is therefore needed on the first run. Review generated manifests before using them. Input ownership and licensing remain the user's responsibility.

## Support boundary

This release is non-commercial and single-player only. It targets GTA San Andreas PC 1.0 US and the renderer branch represented by this build. No warranty is made for other executables, cracked copies, multiplayer clients, or third-party total conversions. Keep the original game files untouched and remove the package to uninstall.

## First-launch safety / Безопасный первый запуск

The release contains `glslangValidator.exe` beside the render driver. It is
mandatory: `VulkanShader.cpp` launches this exact file from the driver directory
to compile shaders on first use; a package without it is invalid. Do not remove
or replace it with a PATH-only installation.

For recovery, back up the root-level `rh_config.cfg`, copy
`remaster/rh_config.safe.json` to the game root as `rh_config.cfg`, and launch
once. This safe-mode preset forces Raster mode and disables all optional
EngineConfigBlock features. Restore the backup after the renderer starts.

Пакет содержит обязательный `glslangValidator.exe` рядом с драйвером. Он нужен
`VulkanShader.cpp` для компиляции шейдеров при первом запуске; пакет без него
недействителен. Для восстановления сохраните корневой `rh_config.cfg`,
скопируйте `remaster/rh_config.safe.json` в корень под именем `rh_config.cfg`,
запустите игру один раз и затем восстановите резервную копию.
