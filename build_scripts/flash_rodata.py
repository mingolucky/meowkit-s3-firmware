"""Use the MK S3's 16 MB flash for its full built-in app/data corpus.

Arduino 2.0.6's S3 linker map caps DROM at 8 MB, including the IROM padding.
The S3 has a 32 MB data virtual address window; the linked flash image plus
the MK's 8 MB PSRAM fit in that window. Only the DROM length changes here.
SDK files, executable addresses, partitions and bootloader stay untouched.
"""
from pathlib import Path
import os


def patch_memory(source):
    old = "drom0_0_seg (R) : org = 0x3C000020, len = 0x800000-0x20"
    new = "drom0_0_seg (R) : org = 0x3C000020, len = 0x1000000-0x20"
    if source.count(old) != 1:
        raise RuntimeError("Unsupported S3 linker layout; review flash/PSRAM map")
    return source.replace(old, new)


def install(env):
    board = env.BoardConfig()
    if board.get("build.mcu") != "esp32s3" or board.get("upload.flash_size") != "16MB":
        raise RuntimeError("MK flash layout requires ESP32-S3 with 16 MB flash")
    sdk = Path(env.PioPlatform().get_package_dir("framework-arduinoespressif32"))
    original = sdk / "tools/sdk/esp32s3/ld/memory.ld"
    modified = patch_memory(original.read_text(encoding="utf-8"))
    target = Path(env.subst("$BUILD_DIR")) / "meowkit-memory.ld"
    target.parent.mkdir(parents=True, exist_ok=True)
    if not target.exists() or target.read_text(encoding="utf-8") != modified:
        target.write_text(modified, encoding="utf-8")
    flags = list(env["LINKFLAGS"])
    if flags.count("memory.ld") != 1:
        raise RuntimeError("Cannot locate the framework's -T memory.ld option")
    # Keep the command argument free of the workspace's spaces on Windows.
    flags[flags.index("memory.ld")] = os.path.relpath(
        target, env.subst("$PROJECT_DIR")).replace("\\", "/")
    env.Replace(LINKFLAGS=flags)
    env.Depends("$BUILD_DIR/${PROGNAME}.elf", str(target))
    print("[flash_rodata] MK DROM window 16 MB; SDK unchanged")


if "Import" in globals():
    Import("env")
    install(env)
