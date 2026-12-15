"""Bind the desktop project to the firmware sources and the system SDL2."""
import os
from pathlib import Path
import shutil
import subprocess
import sys

Import("env")

project = Path(env.subst("$PROJECT_DIR"))
root = project.parent
host = project / "host"
lvgl = root / "lib/lvgl"
ui = root / "src/ui"

if not (lvgl / "lvgl.h").is_file() or not (ui / "ui.c").is_file():
    raise SystemExit("Keep lv_emulator at the root of the complete MeowKit-S3 firmware checkout.")


def configure_sdl():
    if sys.platform == "win32":
        gcc = shutil.which("gcc")
        if not gcc:
            raise SystemExit("MSYS2 MinGW GCC was not found on PATH. See lv_emulator/README.md.")
        bin_dir = Path(gcc).resolve().parent
        prefix = bin_dir.parent
        include = prefix / "include/SDL2"
        lib = prefix / "lib"
        if not ((include / "SDL.h").is_file() and (lib / "libSDL2.dll.a").is_file()
                and (bin_dir / "SDL2.dll").is_file()):
            raise SystemExit(f"SDL2 development files and DLL are missing in {prefix}. Install the SDL2 package for the same MSYS2 prefix as GCC.")
        env.AppendUnique(CPPPATH=[str(include)], LIBPATH=[str(lib)], LIBS=["SDL2"])
        env.PrependENVPath("PATH", str(bin_dir))
        print(f"Using SDL2 from {prefix}")
    else:
        pkg_config = shutil.which("pkg-config")
        if not pkg_config:
            raise SystemExit("pkg-config was not found. Install it and the SDL2 development package. See lv_emulator/README.md.")
        cmd = [pkg_config, "--cflags", "--libs", "sdl2"]
        result = subprocess.run(cmd, text=True, capture_output=True)
        if result.returncode:
            raise SystemExit(f"SDL2 was not found by pkg-config. See lv_emulator/README.md.\n{result.stderr.strip()}")
        env.MergeFlags(result.stdout)
        if sys.platform.startswith("linux"):
            env.AppendUnique(LIBS=["m"])


configure_sdl()
env.AppendUnique(
    CPPPATH=[str(path) for path in (host, host / "include", root / "lib", lvgl, root / "src", ui)],
    CPPDEFINES=[("LV_CONF_INCLUDE_SIMPLE", 1), ("LV_LVGL_H_INCLUDE_SIMPLE", 1)],
    CCFLAGS=["-DIRAM_ATTR="],
    CFLAGS=["-std=gnu11"],
)

env.BuildSources("$BUILD_DIR/lvgl", str(lvgl / "src"), "+<*.c> +<**/*.c>")
env.BuildSources(
    "$BUILD_DIR/firmware-ui", str(ui),
    "+<ui.c> +<ui_helpers.c> +<screens/*.c> -<screens/ui_multi_column_picker.c> +<images/*.c> +<fonts/*.c>",
)
env.BuildSources("$BUILD_DIR/host", str(host), "+<*.c>")
