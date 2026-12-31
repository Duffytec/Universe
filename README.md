# universe

人类消失后，昼岸港的列车还在发车。开车穿过夜里的城市，去码头拆回一台旧电机。它能变成无人机上的一块支架，也能随你飞过土星，在黑洞旁边的海滩上等一场浪。

![雨夜驾驶与前方扫描](docs/roam/night.jpg)

**Windows** 解压完整目录，双击 `universe.exe`。**Ubuntu** 在解压目录运行 `./universe`。保留同目录的 `data` 和 `shaders`。游戏离线运行。

[快速开始](Game/START.txt) · [全部操作和 80 个练习起点](Game/PLAY.md) · [上路、换车与三维测绘](docs/Exploration.md) · [性能实测](docs/Exploration-performance.md) · [已验证范围](docs/Resume.md) · [数据、模型与许可](Game/data/NOTICE.md)

### 先开一辆路上遇到的车

主菜单按 **E**。看到想开的车，按 **1** 定格，用滚轮或鼠标悬停选车，**F** 自己开，**J** 自动开。重叠的圆标会分开，左击圆标可直接上车。默认直接响应，驾驶时按 **G** 可切到舒适模式，再按一次切回。觉得转向太慢，可以按 **2 → T** 调高一两挡。**M** 在地图定目的地，**J** 让车自己上路，随时踩刹车或转向接管。按住右键可用轮盘操作。

| 从车流里选一辆 | 原地调校 | 移动中的三维扫描 |
|---|---|---|
| ![选车](docs/roam/handoff.jpg) | ![车库](docs/roam/garage.jpg) | ![移动测绘](docs/roam/sweep.jpg) |

**9** 在左下角看前方障碍。**3 → 4** 开始边走边扫，**8** 导出点云。在游戏外用浏览器打开源码中的 [scan.html](Game/tools/scan.html)，拖入一次采集的文件，可以旋转测距、回放或和相机照片对照。

### 第一次试玩

| 想做什么 | 从主菜单出发 |
|---|---|
| 空中跟拍车流 | **E** 出发，开车时 **Y** 放飞伴飞机，**J** 让车自动驾驶，**V** 手飞无人机。瞄准另一辆车按 **O** 接管 |
| 开车穿过八车道 | **Tab → 车流 → 1** 进上海，**3** 看北京夜景。**W** 起步，**Tab** 进驾驶位。**M** 选目的地，**J** 自动驾驶。转向、踩油门或刹车接管 |
| 去一座熟悉的城市 | **R → /** 搜索地名，**Enter** 预览。**1 / 2 / 3** 选步行、汽车、无人机。按 **Tab** 规划城际路线 |
| 试试自己的零件 | **F12** 进入打印与装配。按 **B** 看示例，也可拖入可信的封闭模型。游戏按体积和所选材料扣除元素 |
| 手动发射火箭 | **F7** 上发射台，**PgUp / PgDn** 换场，**U** 组装，**O** 设俯仰表。**空格** 待命，**Z** 满推，**空格** 分级 |
| 设计轨道或穿过虫洞 | **F6** 进近地轨道，**O** 设计机动，**M** 打开星图。**Tab → 深空 → 2** 直接练穿越，**W / S** 进退，**A / D** 横移 |
| 看浪把飞船掀翻 | **Tab → 深空 → 5**。进入后按 **2** 把返回舱横放，约八秒后看浪冲上岸。按 **4** 改为正对海浪，**3** 下水 |
| 去火星 | **Tab → 火星**。**1** 从轨道下降，**4** 开车穿过水手峡谷，**5** 在火山脚下采样 |
| 到外星地表 | **Tab → 远征**。**2** 飞过比邻星 b 的晨昏线，**3** 驾驶勘探车，**4** 看背面星空，**5** 去夜海 |
| 开始生存 | **Enter** 开始或继续。在港口按 **E** 拆解、制造，**K** 采集，**I** 打印。**P** 往返雪岭 |

**F6** 离开试玩，回到之前的进度。**Esc** 查看操作和设置。按住 **右 Alt** 查看仪表详情，**Esc → H** 固定详细模式。**F2** 隐藏界面，**F3** 查看性能。不同构建可能共用第三版存档，切回旧版前请先看[存档说明](Game/PLAY.md#存档与性能)。

| 雪山与道路 | 进入另一颗星球 |
|---|---|
| ![山脊岩壁和积雪](docs/roam/earth.jpg) | ![从轨道俯瞰火星](docs/roam/mars.jpg) |
| ![手动发射](docs/roam/rocket.jpg) | ![在夜海观察黑洞](docs/roam/shore.jpg) |

### 自行构建

游戏目标名为 `universe`，下方的 `universe_viewer` 是原版行星浏览器。游戏需要 C++17、CMake 3.16+ 和桌面 OpenGL 3.3。仓库内含转换后的资源、GLFW 和 GLEW。构建和普通游玩无需 Python。Linux 使用 X11，基础依赖见下方说明。安装 `pkg-config` 和 `libpulse-dev` 可启用 PulseAudio 音效。

在仓库根目录执行以下命令。Windows 可使用 LLVM-MinGW 和 Ninja，在配置命令末尾添加 `-G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++`。

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --target universe -j 4
cmake --install build --prefix dist/local/universe --component Universe
```

运行测试前先构建测试程序。图形检查需要已登录的图形桌面，使用临时进度，在当前目录写入 `run.log`。Windows 请给下方游戏文件名加上 `.exe`。

```sh
cmake --build build -j 4
cd build
ctest --output-on-failure -j 4
../dist/local/universe/universe --verify --width 1280 --height 720
```

### 世界与数据

当前是离线单人原型。地球采用真实高程、气候和建成区数据，近景道路、港口与建筑按地点生成。可在地球、月球、火星、夜海与赤原着陆。虫洞、回声星域、黑洞旁的着陆区和比邻星 b 的地貌均为游戏设定。太阳系其他行星可近航观测。

行星贴图改编自 [Solar System Scope / INOVE](https://www.solarsystemscope.com/textures/)，遵循 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)。星表改编自 [David Nash 的 HYG](https://github.com/astronexus/HYG-Database)，遵循 [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/)。其余数据和模型的来源、改动与许可逐项列在[资源说明](Game/data/NOTICE.md)。

早期版本可查阅[上版画面](docs/OrbitalFoundry.md)、[上版性能记录](docs/OrbitalFoundry-performance.md)、[地月航行与潮汐](docs/DeepTide.md)、[第二版性能记录](docs/DeepTide-performance.md)、[第一版设计](docs/FarTide.md)和[第一版性能记录](docs/Performance.md)。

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
./build/universe_viewer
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
./build/universe_viewer.exe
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
