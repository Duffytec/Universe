![universe · 宇航员站在夜海岸边，远处的黑洞照亮了迎面而来的浪](docs/gallery/universe.jpg)

<p align="center">
  <a href="Game/CMakeLists.txt"><img src="docs/badges/cpp.svg" alt="C++ 17"></a>
  <a href="CMakeLists.txt"><img src="docs/badges/cmake.svg" alt="CMake 3.16+"></a>
  <a href="Game/Main.cpp"><img src="docs/badges/opengl.svg" alt="OpenGL 3.3 Core"></a>
  <a href="third_party/glfw/CMakeLists.txt"><img src="docs/badges/glfw.svg" alt="GLFW 3.5.0"></a>
  <a href="docs/Exploration-performance.md"><img src="docs/badges/arch.svg" alt="Arch x86-64"></a>
  <a href="#从源码构建"><img src="docs/badges/platform.svg" alt="OS Windows · Linux"></a>
</p>

<p align="center">
  <strong>去雪岭滑一趟雪，去黑洞边等一场潮。</strong><br>
  universe 是一款离线单人科幻沙盒游戏。去哪儿，怎么走，带什么上路，都由你决定。
</p>

<p align="center">
  <a href="#从源码构建">构建</a> ·
  <a href="Game/START.txt">快速开始</a> ·
  <a href="Game/PLAY.md">操作手册</a> ·
  <a href="docs/Exploration.md">测绘</a> ·
  <a href="docs/Exploration-performance.md">实测</a>
</p>

## 在地球上，随便走走

人类消失后，昼岸港的列车还在准点进站。按 **E** 进入自由探索，挑一辆路过的车开走。夜里下起雨，可以让车自己开，换到无人机上，看车灯穿过路口。

<p align="center">
  <img src="docs/gallery/harbour.jpg" width="49%" alt="日落时分，港池倒映着昼岸港的高楼和斜拉桥">
  <img src="docs/gallery/rain.jpg" width="49%" alt="雨夜的八车道，车灯映在湿路面上">
</p>

坐火车到雪岭，沿着山谷滑下去。回到港口，按 **F12** 试试打印和装配。给小艇加一对浮筒，再把自己设计的 OBJ 或 STL 零件装上去。把重物往一侧挪一点，看看船会往哪边倾。

<p align="center">
  <img src="docs/gallery/ski.jpg" width="49%" alt="沿雪谷滑下，身后留下两道雪板印">
  <img src="docs/gallery/jet.jpg" width="49%" alt="装上双浮筒的自制小艇在港内留下两道尾流">
</p>

## 从海面到轨道

按 **F7** 到海上发射台。自己推油门、调俯仰、分级，或让飞行辅助接手。飞过云层后，地球上空只剩一道很薄的蓝光。

<p align="center">
  <img src="docs/gallery/launch.jpg" width="49%" alt="海面霞光中的火箭和发射塔">
  <img src="docs/gallery/orbit.jpg" width="49%" alt="飞船点火掠过地球蓝色的大气层边缘">
</p>

入轨后，试着规划一次地月往返，观察飞船再入大气层时的变化。也可以去火星，选一处着陆点，开着勘探车进水手峡谷。

<p align="center">
  <img src="docs/gallery/mars.jpg" width="49%" alt="从飞船俯瞰火星和它稀薄的大气层">
  <img src="docs/gallery/reentry.jpg" width="49%" alt="飞船返回地球时，炽热的气流包裹着舱体">
</p>

想去封面上的海岸，可以飞到土星附近，穿过虫洞，在夜海上空部署测绘卫星。等它扫出海岸线，再找地方降落。看完一场潮，比较一下自己的钟和地球上的钟。

## 激光雷达与相机

**原色与微光。** 两张照片来自同一机位。按 **6** 切换相机模式，看看路边树影里停了几辆自行车。

<p align="center">
  <img src="docs/gallery/camera.jpg" width="49%" alt="原色相机拍下的夜间车流">
  <img src="docs/gallery/lowlight.jpg" width="49%" alt="同一机位切到微光模式，路边的树和自行车清晰可见">
</p>

**深度图与激光雷达点云。** 左图用暖色标出近处的货车和树木。右图是无人机测得的街区高度，蓝色是路面，红色是屋顶。

<p align="center">
  <img src="docs/gallery/depth.jpg" width="49%" alt="街道深度图，前方货车和近处路面呈暖色">
  <img src="docs/gallery/survey.jpg" width="49%" alt="无人机从空中测绘街区，点云按高度着色">
</p>

按 **3** 边走边扫，再按 **4** 连续环扫。按 **9** 定格，选两点量距离，按 **8** 在本机保存点云和标定数据。用浏览器打开源码里的 [scan.html](Game/tools/scan.html)，拖入采集文件，即可旋转、测距、回放路线。单视角实时采集还能对照同一帧的原始照片。[查看采集方法与模拟范围](docs/Exploration.md#用激光雷达选路线)

## 开始游戏

已有游戏包时，请完整解压，保留 `data` 和 `shaders`。Windows 双击 `universe.exe`，Ubuntu 在游戏目录运行 `./universe`。从 GitHub 下载的源码需要先[构建](#从源码构建)。

主菜单按 **E** 漫游，按 **Enter** 开始或继续生存，按 **Tab** 进入练习场。游玩时按 **F2** 隐藏界面，按 **Esc** 查看操作与设置。

<details>
<summary>第一次试玩 · 换车、制造、发射与深空旅行</summary>

按 **1** 定格车流，用滚轮或鼠标悬停选车，**F** 自己开，**J** 自动开。**M** 选目的地，**J** 出发，转向或踩刹车随时接管。**G** 切换舒适模式，**2 → T** 调校转向和动力。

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

**F6** 离开试玩，回到之前的进度。按住 **右 Alt** 查看仪表详情，**Esc → H** 固定详细模式。不同构建可能共用第三版存档，切回旧版前请看[存档说明](Game/PLAY.md#存档与性能)。

</details>

## 从源码构建

游戏使用 **C++17、CMake 3.16+、桌面 OpenGL 3.3 Core**。仓库包含 GLFW、GLEW 和转换好的资源。编译与游玩无需 Python。

<details>
<summary>Windows 和 Ubuntu 的构建环境</summary>

**Windows** 可使用 LLVM-MinGW 与 Ninja。在配置命令末尾加上 `-G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++`。使用 MSYS2 MinGW64 的安装步骤见[工具链说明](docs/Viewer.md#windows-构建)。

**Ubuntu** 使用 X11。安装编译器、CMake 和图形开发库。

```sh
sudo apt update
sudo apt install -y build-essential cmake libglu1-mesa-dev libx11-dev \
  libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev
```

额外安装 `pkg-config` 和 `libpulse-dev` 可启用 PulseAudio 音效。

</details>

在仓库根目录运行以下命令。完成后，打开 `dist/local/universe` 下的游戏程序。

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --config Release --target universe -j 4
cmake --install build --config Release --prefix dist/local/universe --component Universe
```

<details>
<summary>运行测试和图形自检</summary>

图形自检需要可用的图形桌面。它使用临时进度，在当前目录写入 `run.log`。Windows 请给最后一行的程序名加上 `.exe`。

```sh
cmake --build build --config Release -j 4
cd build
ctest -C Release --output-on-failure -j 4
../dist/local/universe/universe --verify --width 1280 --height 720
```

</details>

## 世界与数据

当前是离线单人原型。地球采用真实高程、气候和建成区数据，近景道路、港口与建筑按地点生成。可在地球、月球、火星、夜海与赤原着陆。虫洞、回声星域、黑洞旁的着陆区和比邻星 b 的地貌均为游戏设定。太阳系其他行星可近航观测。

行星贴图改编自 [Solar System Scope / INOVE](https://www.solarsystemscope.com/textures/)，遵循 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)。星表改编自 [David Nash 的 HYG](https://github.com/astronexus/HYG-Database)，遵循 [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/)。其余数据和模型的来源、改动与许可逐项列在[资源说明](Game/data/NOTICE.md)。

游戏源码采用 [GPL v3](LICENSE)。原版行星浏览器保留为独立目标 [universe_viewer](docs/Viewer.md)。[已验证范围与已知限制](docs/Resume.md)

<details>
<summary>早期版本与性能记录</summary>

早期版本可查阅[上版画面](docs/OrbitalFoundry.md)、[上版性能记录](docs/OrbitalFoundry-performance.md)、[地月航行与潮汐](docs/DeepTide.md)、[第二版性能记录](docs/DeepTide-performance.md)、[第一版设计](docs/FarTide.md)和[第一版性能记录](docs/Performance.md)。

</details>
