# MeowKit-S3 桌面 UI 模拟器

本项目在电脑上编译和运行固件现有的 LVGL 界面，便于修改布局、检查交互和做界面回归。SDL2 窗口以 **320 × 240** 的逻辑分辨率显示设备屏幕。只需完整的固件仓库和电脑即可跟随本指南操作。

请保留完整固件仓库，并在 VS Code 中**单独打开 `lv_emulator` 文件夹**。`lv_emulator/platformio.ini` 定义桌面工程，并引用同仓库的 `src/ui` 和 `lib/lvgl`。仓库根目录的 `platformio.ini` 负责 ESP32-S3 固件构建。

Windows、macOS 和 Linux 使用同一份代码和 `native` 环境。第 2 节按系统安装编译器和 SDL2，第 3 节起的构建、运行和自检命令通用。

## 实现与参考工程

- 桌面工程使用 PlatformIO `native@1.2.1`，环境名为 `native`。
- 构建脚本从同仓库编译 **LVGL 8.3.11** 和 `src/ui` 下的界面、图片及字体。
- 桌面与浏览器共用 `host` 下的模拟逻辑和硬件服务桥接。
- SDL2 将 LVGL 渲染的像素绘制到窗口，并把键盘、鼠标或触屏事件传给模拟逻辑。

请安装 **SDL2 2.0.18 或更新版本**的开发包。缩放坐标自检使用从该版本开始提供的 SDL 函数。[SDL_RenderWindowToLogical](https://wiki.libsdl.org/SDL2/SDL_RenderWindowToLogical)

项目参考 M5Stack 示例的 PlatformIO Native 与 SDL2 桌面部署方式。MeowKit-S3 的界面、LVGL 配置和输入逻辑取自本固件仓库。[M5Stack 示例](https://github.com/m5stack/lv_m5_emulator)

| 路径 | 用途 |
|---|---|
| `platformio.ini` | 独立桌面工程及 `native` 环境。 |
| `platformio_build.py` | 选择系统 SDL2，编译共享宿主与原始 UI/LVGL。 |
| `src/main.c` | SDL 窗口、键鼠/触摸输入、启动参数与桌面自检。 |
| `host/core.c`、`host/meowkit_sim.h` | 桌面/浏览器共用的渲染、导航和宿主接口。 |
| `host/bridges.c`、`host/include/` | 硬件服务的内存模拟及兼容头文件。 |
| `../src/ui`、`../lib/lvgl` | 实际固件 UI、素材、字体和 LVGL 源码。 |

## 1. 安装 VS Code 与 PlatformIO

1. 安装 [Visual Studio Code](https://code.visualstudio.com/)。
2. 在扩展商店安装官方 [PlatformIO IDE](https://marketplace.visualstudio.com/items?itemName=platformio.platformio-ide)，等待其初始化完成。
3. 选择 **File → Open Folder…**，打开本仓库的 `lv_emulator` 文件夹。
4. 从 PlatformIO 工具栏打开 **PlatformIO Core CLI** 终端，后续命令均在此目录执行。

PlatformIO IDE 已包含 Core CLI，无需再安装一套 `pio`。若普通终端提示找不到 `pio`，先使用 PlatformIO 提供的终端。[PlatformIO 官方安装说明](https://docs.platformio.org/en/latest/integration/ide/vscode.html)

Native 需要系统提供本机编译器和 SDL2。请完成对应操作系统的依赖安装。[PlatformIO Native 文档](https://docs.platformio.org/en/stable/platforms/native.html)

## 2. 安装系统依赖

### Windows MSYS2 MINGW64

本工程的 Windows 验证路径使用 64 位 **MINGW64**。安装 MSYS2 后，在 **MSYS2 MINGW64** 终端执行以下命令。[MSYS2 下载与安装](https://www.msys2.org/)

```sh
pacman -S --needed mingw-w64-x86_64-gcc mingw-w64-x86_64-SDL2
```

把 `C:\msys64\mingw64\bin` 加入 Windows 用户 `PATH`，关闭并重新打开 VS Code，让扩展和终端读取新环境。若 MSYS2 安装在其他位置，替换对应路径。

把所选的 `mingw64\bin` 放在其他编译器目录之前。构建脚本根据找到的 `gcc.exe` 定位同一前缀中的 SDL2 头文件、链接库和运行时 DLL。

在 VS Code 的 PowerShell 终端检查实际使用的编译器和 SDL2 文件。

```powershell
where.exe gcc
where.exe g++
gcc --version
g++ --version
Test-Path 'C:\msys64\mingw64\include\SDL2\SDL.h'
Test-Path 'C:\msys64\mingw64\lib\libSDL2.dll.a'
Test-Path 'C:\msys64\mingw64\bin\SDL2.dll'
```

三个 SDL2 文件检查应返回 `True`。编译器的首个路径应位于所选的 MSYS2 前缀下。

以下命令把选定的前缀临时加入当前 PowerShell 的搜索路径。

```powershell
$env:Path = 'C:\msys64\mingw64\bin;' + $env:Path
```

临时调整后从同一个终端运行 `pio`。如果希望 VS Code 工具栏也使用此路径，可以修改用户 `PATH` 并重启 VS Code。

### Windows 已有 UCRT64 环境

如果已经使用 **MSYS2 UCRT64**，在相应终端安装这组配套包。

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-SDL2
```

把上文路径中的 `mingw64` 换成 `ucrt64`，用这一前缀的编译器、头文件、链接库和 DLL 一起构建。UCRT64 待实测。[MSYS2 环境区别](https://www.msys2.org/docs/environments/)

### macOS

执行以下命令安装 Xcode Command Line Tools。

```sh
xcode-select --install
```

使用 Homebrew 安装 SDL2 和 `pkg-config`。[Homebrew 安装](https://brew.sh/)

```sh
brew install sdl2 pkg-config
```

检查编译器版本以及 `pkg-config` 识别的 SDL2。

```sh
cc --version
c++ --version
pkg-config --modversion sdl2
pkg-config --cflags --libs sdl2
```

Apple Silicon 使用 arm64 的编译器和 SDL2，Intel Mac 使用 x86_64。若在 Rosetta 终端下构建，请统一终端、编译器和 SDL2 的架构。构建脚本用 `pkg-config sdl2` 定位依赖。

### Linux（Ubuntu / Debian）

```sh
sudo apt update
sudo apt install build-essential libsdl2-dev pkg-config python3-venv
```

在终端检查编译器和 SDL2 版本。

```sh
gcc --version
g++ --version
pkg-config --modversion sdl2
pkg-config --cflags --libs sdl2
```

其他发行版请安装等价的本机 C/C++ 工具链、SDL2 **开发包**和 `pkg-config`。[SDL2 官方安装说明](https://wiki.libsdl.org/SDL2/Installation)

桌面窗口需要可用的图形会话。SSH、容器、CI 和没有图形环境的 WSL 可运行第 5 节的无窗口自检。

## 3. 编译与运行

在 `lv_emulator` 的 PlatformIO 终端编译桌面程序。

```sh
pio run -e native
```

编译成功后，通过 Native 的 `exec` 目标打开窗口。

```sh
pio run -e native -t exec
```

首次构建需要下载 PlatformIO Native 平台包。LVGL、UI 源码和素材从同仓库读取。修改 `src/ui` 后，关闭窗口并重新执行 `exec`，PlatformIO 会先编译更新的文件，再启动模拟器。

在 VS Code 的 PlatformIO **Project Tasks → native** 下也可以执行 **Build**。用终端的 `exec` 目标启动桌面程序。[Native 运行目标](https://docs.platformio.org/en/stable/platforms/native.html#running-of-program)

### Windows PowerShell 找不到 `pio`

看到 `CommandNotFoundException` 时，可以从 **PlatformIO Core CLI** 终端重试。若 PlatformIO Core 已安装到 Windows 默认位置，也可以在 `lv_emulator` 目录用完整路径启动。

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" run -e native -t exec
```

如果希望在同一个 PowerShell 中继续使用文档中的 `pio` 简写，把 PlatformIO 的 `Scripts` 目录临时加到当前终端的 `PATH`。

```powershell
$env:Path = "$env:USERPROFILE\.platformio\penv\Scripts;$env:Path"
pio --version
pio run -e native -t exec
```

新开的 PowerShell 需要重新执行这行 `PATH` 设置，也可以直接使用完整路径命令。

### 清理构建缓存

以下命令清理并重建当前桌面工程。

```sh
pio run -e native -t clean
pio run -e native
```

清理范围限于当前桌面工程的构建缓存。

## 4. 操作方式

默认以 2 倍大小打开。固件画面的分辨率为 **320 × 240**，窗口的显示区域为 **640 × 480**。拖动窗口边缘可以调整大小，画面保持 4:3，鼠标和触摸坐标映射到原始屏幕。Windows 高 DPI 桌面使用 SDL2 2.24 或更新版本可按物理像素显示。其他系统的截图像素尺寸取决于桌面缩放。[SDL2 Windows DPI 说明](https://wiki.libsdl.org/SDL2/SDL_HINT_WINDOWS_DPI_AWARENESS)

| 操作 | 作用 |
|---|---|
| 鼠标左键点击、按住拖动 | 对应设备触摸点击、滑动及滑块拖动。 |
| 触摸屏单指操作 | 对应 LVGL 指针输入；同一时刻处理一根手指。 |
| 方向键 | 对应摇杆四个方向。 |
| `A` 或 `Enter` | 对应设备 A 键。 |
| `B` 或 `Esc` | 对应设备 B 键，通常用于返回上一层。 |
| `F1` / `F2` / `F3` | 直接进入主页 / 应用目录 / 时钟。 |
| `F4` / `F5` / `F6` | 直接进入快捷设置 / SD 文件 / 详细设置。 |
| `F7` | 切换模拟 SD 卡的插入、移除状态。 |
| `Ctrl+Q` 或关闭窗口 | 退出模拟器。 |

在主页按左、右、上、下，分别进入应用目录、快捷设置、时钟和 SD 文件。在上述页面按相反方向可返回主页。主页也支持固件的触摸手势，右滑进应用目录、左滑进设置、下滑进时钟、上滑进 SD 文件。

双击时钟表盘可设置日期和时间。详细设置包含 Display、Sound、Connect、Time、System 五个标签，用方向键上和下切换。此页 A 返回主页，B 返回快捷设置。SD 文件页的 B 先退一层目录，到根目录后返回主页。

F1–F7 是桌面模拟器的调试快捷键。部分笔记本需要同时按 `Fn` 才能发送这些键。

### 启动参数

以下命令分别查看参数帮助和用 1 倍原始尺寸打开窗口。

```sh
pio run -e native -t exec --program-arg=--help
pio run -e native -t exec --program-arg=--scale --program-arg=1
```

`--scale` 接受 1–6 的整数，默认值为 2，用于设置窗口的初始放大倍数。

## 5. 可选自检

```sh
pio run -e native -t exec --program-arg=--smoke
```

`--smoke` 使用 SDL 的 dummy 视频驱动、隐藏窗口和软件渲染器执行内置检查，完成后退出。检查内容包括原生 LVGL 帧与 SDL 像素读回、方向键和快捷路由、A/B 别名、鼠标和单指输入、失焦时释放指针、模拟 SD 热插拔，以及缩放留边的坐标映射。

预期输出包含多条 `PASS`，最终以 `SMOKE PASS` 汇总，并返回退出码 0。若出现 `SMOKE FAIL` 或非零退出码，请保留日志中最早的错误。Windows MINGW64 已通过内置自检，并实际打开窗口验证了主页、应用目录、键盘导航和鼠标点击。macOS、Linux 和物理触摸屏待实测。

## 6. 覆盖范围

本项目用于系统 UI 的外观和交互验证，包括主页、应用目录、时钟、设置、SD 文件浏览、Wi-Fi 列表和键盘、日期/时间选择器、USB 共享界面及相关对话框。

应用目录保留固件的应用入口和图标。点击入口会在启动终端显示预览提示，模拟范围到应用目录为止。

电池、Wi-Fi、SD、USB 和设备设置使用本地模拟数据。驱动、时序、Flash/PSRAM、无线连接和电源行为的验证需要在 MeowKit-S3 上进行。

宿主设置和示例文件保存在当前进程的内存中。点击系统界面中的重启会关闭模拟器窗口，重新运行 `exec` 即可恢复默认界面。

## 7. 常见问题

| 现象 | 检查与处理 |
|---|---|
| 出现 `esp32s3box`、Xtensa 工具链或串口上传提示 | 当前打开的是仓库根目录。改为单独打开 `lv_emulator`，使用 `native` 环境。 |
| `pio` 无法识别 | 使用 PlatformIO Core CLI 终端。Windows PowerShell 也可使用第 3 节中的完整路径。 |
| `gcc` / `g++` 找不到 | Native 不自带编译器。安装本机工具链，修正 `PATH`，重新启动 VS Code。 |
| 找不到 `SDL.h` 或链接时找不到 `SDL2` | 安装 SDL2 开发包；Windows 检查头文件、链接库与编译器来自同一前缀，macOS/Linux 检查 `pkg-config --cflags --libs sdl2`。 |
| Windows 启动提示缺少 `SDL2.dll`、`libgcc_s_seh-1.dll` 等 | 让运行进程的 `PATH` 包含编译时所用的同一 MSYS2 `bin` 目录，不要从其他工具链随意复制 DLL。 |
| `file format not recognized`、`wrong architecture` 或 `incompatible target` | 检查 32/64 位、MINGW64/UCRT64、arm64/x86_64 是否混用。统一依赖后执行 `clean` 再编译。 |
| 提示相邻 UI/LVGL 源码不存在 | 需要完整仓库结构；恢复 `../src/ui` 和 `../lib/lvgl`，不要只复制模拟器目录。 |
| LVGL 版本或颜色配置检查报错 | 使用仓库自带的 LVGL 8.3.11 与宿主配置，不要替换为 M5 示例下载的另一版本。 |
| SDL 报没有可用视频设备，或窗口无法出现 | 在有图形桌面的本机会话运行；检查远程会话/WSL 的显示支持和 SDL 视频后端。 |
| 改了系统 `PATH` 但 VS Code 仍使用旧编译器 | 完全退出并重开 VS Code，再检查 `where.exe gcc` 或 `command -v gcc`。 |

反馈构建问题时，请附上操作系统/CPU 架构、`pio --version`、编译器路径与版本、SDL2 检查结果，以及完整构建日志中最早出现的错误。
