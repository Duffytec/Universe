# Universe

## 远潮 · 地月航行与潮汐

人类消失后，昼岸港的列车还在发车。你可以去雪岭等日落，也可以回收物资，接管无人车，造出自己的飞船。穿过虫洞，在黑洞旁等一场大潮，把两只钟的记录带回地球。

![驾驶舱内穿越虫洞](docs/deep-tide/transit.jpg)

### 开始玩

Windows 解压后双击 `far_tide.exe`。Linux 运行 `./far_tide`。完整保留 `data` 和 `shaders`，无需联网。

| 想做什么 | 操作 |
|---|---|
| 直接看穿越和巨浪 | 主菜单 **F10**。约 49 秒后自动交还控制。**F6** 返回原进度 |
| 从港口出发 | **Enter** 开始或继续，靠近物资箱、制造台或飞船按 **E**。地球步行时 **P** 往返雪岭，按住 **T** 看昼夜 |
| 看太阳、月球与行星 | **F6** 试飞，**M** 开星图。**G** 地月系，**Z** 距离比例，**Tab** 恒星图。选中天体后 **Enter** 近看，**F** 领航 |
| 体验相对论飞行 | 深空 **W/S** 调速，**空格** 刹车，**X** 后视，右键环视，**R** 回到地球或当地行星 |
| 看夜海的潮汐预报 | **F6 → F** 过虫洞，出洞后再按 **F** 着陆。**M → H** 发射卫星，完成测绘后按 **G**。拖动曲线，**Enter** 等待 |
| 去比邻星 b | 试飞时在地球近轨按 **M → 2 → F**。正式进度需要先交回夜海记录 |

[完整操作与存档](Game/PLAY.md) · [地图和物理模型](docs/DeepTide.md) · [性能实测](docs/DeepTide-performance.md) · [数据与许可](Game/data/NOTICE.md)

| 港口入夜 | 雪岭山谷 |
|---|---|
| ![港口](docs/deep-tide/harbour.jpg) | ![雪岭](docs/deep-tide/alpine.jpg) |
| 地球地图 | 太阳系轨道 |
| ![世界地图](docs/deep-tide/earth.jpg) | ![太阳系](docs/deep-tide/solar.jpg) |
| 黑洞下的涌浪 | 潮汐预报 |
| ![大浪](docs/deep-tide/tide.jpg) | ![预报](docs/deep-tide/forecast.jpg) |

### 自行构建

游戏使用 C++17、CMake 3.16+ 与桌面 OpenGL 3.3。Linux 采用 X11，可安装 `pkg-config libpulse-dev` 启用音效。仓库内包含打包后的星表、地月星历、地形和贴图，构建无需 Python。下方原版说明列有基础系统依赖。

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --target far_tide -j 4
cmake --install build --prefix dist/DeepTide --component FarTide
```

若要运行测试，继续构建测试程序。图形流程检查需要已登录的图形桌面，在当前目录写入 `run.log` 并使用临时进度。Windows 可用同目录的 `Benchmark.cmd` 测试 21 个视角。

```sh
cmake --build build --target mixer_test cosmos_test navigation_test relay_test flight_test -j 4
ctest --test-dir build --output-on-failure
./dist/DeepTide/far_tide --verify --width 1280 --height 720
```

当前为离线单人原型。地球、夜海、赤原提供四个有限范围的地面区域。星表可浏览，飞船可在三个星系内巡航。外星地形、虫洞和回声星域是虚构设定。行星贴图改编自 [Solar System Scope / INOVE](https://www.solarsystemscope.com/textures/)，遵循 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)。恒星目录改编自 [David Nash 的 HYG](https://github.com/astronexus/HYG-Database)，遵循 [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/)。

第一版存档和交付目录单独保留。历史资料可查阅[原型设计](docs/FarTide.md)和[第一版性能记录](docs/Performance.md)。

## 原版行星浏览器

`Universe` 是一个基于 `C++11 + OpenGL + GLFW + GLEW` 的程序化宇宙/行星渲染示例。仓库现在已经内置 `GLFW` 和 `GLEW` 源码，`git pull` 后会优先使用 `third_party/` 里的依赖进行构建。

## 依赖

- CMake 3.16+
- 支持 OpenGL 的桌面图形驱动
- GLU
- C++11 编译器，构建游戏时需要支持 C++17

## 当前支持的平台

- Linux: 已验证可通过 CMake 编译
- Windows: 使用 MinGW 构建

## Linux 构建

Ubuntu/Debian 可先安装构建工具和系统 OpenGL/X11 依赖：

```bash
sudo apt update
sudo apt install -y \
  build-essential \
  cmake \
  libglu1-mesa-dev \
  libx11-dev \
  libxrandr-dev \
  libxinerama-dev \
  libxcursor-dev \
  libxi-dev
```

构建：

```bash
cmake -S . -B build
cmake --build build -j
```

运行：

```bash
./build/universe
```

如果运行时出现 `glfwInit failed`，通常不是源码问题，而是当前会话没有可用桌面图形环境、OpenGL 驱动未安装完整，或者是在受限/无头环境中启动。

## Windows 构建

使用 `MSYS2 MinGW64`。仓库已自带 `GLFW` 和 `GLEW`，Windows 不需要再单独安装这两个库。

1. 安装 `MSYS2`
2. 打开 `MSYS2 MinGW 64-bit` 终端
3. 安装依赖

```bash
pacman -S --needed \
  mingw-w64-x86_64-toolchain \
  mingw-w64-x86_64-cmake \
  mingw-w64-x86_64-ninja
```

4. 配置并构建

```bash
cmake -S . -B build -G Ninja
cmake --build build
```

5. 运行

```bash
./build/universe.exe
```

如果 Windows 上仍然报 `glfw3` 或 `GLEW` 未找到，优先检查：

- 是否在 `MSYS2 MinGW 64-bit` 终端里运行，而不是普通 `MSYS` 终端
- `cmake` 是否来自 MinGW 环境而不是其他 Windows 安装

## 项目结构

```text
Universe/
|-- Application/
|-- Game/
|-- Geometry/
|   `-- QuadtreeTerrain/
|-- GL/
|   `-- OpenGL.h
|-- Math/
|   `-- VectorMath/
|-- Shaders/
|   `-- GLSL/
|-- third_party/
|   |-- glfw/
|   `-- glew/
|-- CMakeLists.txt
|-- ProcedurusMain.cpp
|-- README.md
`-- LICENSE
```

## 运行说明

- `W/A/S/D`: 平移移动
- `↑/↓/←/→`: 旋转视角
- `Q/E`: 滚转
- 鼠标左键拖拽: 旋转视角
- 鼠标中键拖拽: 平移
- 鼠标右键拖拽: 缩放/前后移动
- `Esc`: 退出
- `F1`: 显示/隐藏控制说明
- `F2`: 显示/隐藏轨道
- `F3`: 线框模式切换
- `F4`: 冻结 LOD
- `F5`: 时间反向
- `0-9`: 时间单位切换
- 小键盘 `+/-`: 调节地形分裂距离
- `Del`: 删除当前指向的天体并生成粒子特效
- `R`: 重置场景
- `Alt + T/O/G/L/F/H`: 调整行星地形参数，按住 `Shift` 反向调整

## 说明

- 仓库不再包含历史构建目录、旧 IDE 工程文件和过时的 `GLee` 代码
- 当前推荐的唯一构建入口是 `CMakeLists.txt`
- `CMake` 会优先使用仓库内置的 `third_party/glfw` 和 `third_party/glew`

## 许可证

详见 `LICENSE`。
