# AeroStudio 2D 游戏全流程研发审计与工程优化报告
**—— 基于旗舰级 2D 横版动作平台样板《Cyber Knight: Neon Ruins》的五角色实战验收**

- **审计对象**：`AeroStudio`（自举解耦工作台 Layer 1–4 + `Aero.UI.Workbench` Shell）与 `AeroEngine`（零 RTTI `/GR-` 运行时、渲染器、2D 物理与独立播放器）双仓协同体系
- **样板工程**：`examples/2d_cyber_knight`（《赛博骑士：霓虹遗迹》，涵盖 27 个真实项目资产、20 个主关卡实体、骨骼状态机、AI 状态图、RealScript 玩法脚本与 XAML HUD）
- **本地化范围**：聚焦英文（`en`，`ui/Language-en.xaml`）与简体中文（`zh`，`ui/Language-zh.xaml`）双语对齐与无重叠自适应布局验收
- **质量门禁状态**：**AeroEngine CTest 3/3 (100%)** · **AeroStudio CTest 8/8 (100%)** · **Unified Workbench E2E 219 项 Schema 校验通过 + INFRA/T1/T4 回归与 S2D-01..05 五角色全链路 E2E 全部通过** · **独立导出 `CyberKnight.exe` 真机与无头运行 0 报错通过**

---

## 一、 执行摘要（Executive Summary）

本次专项工程以一个真实 5 人独立游戏工作室的完整协作分工（**关卡策划、2D 技术美术与动效师、玩法与 AI 程序员、游戏 UI 与本地化设计师、QA 与构建发布工程师**）为基准，在 `AeroStudio` 中从零构建并打磨旗舰级 2D 横版动作平台垂直切片 **`examples/2d_cyber_knight`**，同时对工作台 UI 面板有效性、交互一致性、组件/材质/项目参数落盘闭环，以及 `AeroStudio <-> AeroEngine` 双仓契约完备性进行了端到端穿透式审计与闭环修复。

通过本次审计与联合攻坚，团队共识别并根治了 **26 项关键工程与体验问题**，核心突破包括：
1. **打通 2D 核心创作闭环**：Tilemap 调色盘实现真正的 4-bit 邻接 AutoTile 掩码刷涂、多图层独立显隐/增删、Tileset 快速绑定与视口左键直接绘制（含单笔合并撤销）；2D 视口新增 `RectTransform`（`T` 键）四角拖拽缩放 Gizmo 与 XY 平面（`Z=0`）`SpriteSlice` 子图集精准拖放。
2. **根治检视器与项目设置“改而不存 / 重选归零”顽疾**：修复 `.amat` 材质检视器重选资产时回退默认值的问题；打通 `.import` 像素滤镜（`filter=nearest`）、`ppu`、网格与 9-Slice 九宫格切片在编辑器、引擎渲染器与 `.aeropak` 打包器三端的完整消费链；将只读 `ProjectSettings` 升级为可交互式编辑并持久化 `2D/3D` 渲染模式、`InputMap` 按键映射与 `Physics Layers` 碰撞矩阵的配置中心。
3. **统一四端脚本 SDK 真源与状态图代码生成**：新建 `include/aero_studio/lang/EngineScriptSdkManifest.hpp`，彻底消除 CLI LSP、DAP 调试器、UI 沙盒与 AOT 打包器之间的桩代码分叉，补齐 10 项 2D 精灵/旋转/盒体重叠检测/实时 HUD 绑定 API 及 `Aero.Behavior` 便捷方法；修复 `.agraph` 状态图 `on_enter` / `on_tick` 钩子未发射的缺陷。
4. **修复独立导出游戏启动与跨进程 IPC 性能瓶颈**：修复 `PlayerMain.cpp` 双击无参启动仅跑 2 帧即退出的致命问题，补齐 Win32 键盘事件转发、`.aeroproj` 输入绑定解析与 `.aeropak` 虚拟文件系统临时缓存解包；在 QA 集成阶段定位并修复 `ExternalProcessRuntimeBridge::SendRpcRequest` 单字节 `ReadFile` 系统调用瓶颈（改为 64 KB 块缓冲读取），使软件光栅化模式下跨进程帧拉取从 **~9,850 ms/帧降至 ~1.5 ms/帧（提速超 6,500 倍）**，`S2D-05` 端到端真机 PIE + 打包测试总耗时缩短至 **~31 秒**。

---

## 二、 五大工作室角色研发 `2d_cyber_knight` 全流程体验纪实

### 2.1 角色一：关卡与系统策划（Level & Systems Designer）
- **核心任务**：搭建 `scenes/NeonRuins.ascene` 主关卡（含背景装饰层 `BgRuinsTilemap`、28×8 主地形碰撞层 `WorldTerrainTilemap`、单向跳台 `HighBridgeTilemap`、移动浮桥 `MovingBridge`、4 枚 `EnergyCell` 预制体实例、2 台 `PatrolDrone` 巡逻无人机、尖刺陷阱与终点传送门 `ExitPortal`），并调校 2D 正交相机手感。
- **修复前痛点**：
  1. Tilemap 面板点击 `Auto-Tile` 仅翻转前端布尔变量，未向 C++ 派发命令，也未写回 `Tilemap2D/AutoTile`；图层显隐按钮忽略 `layerIdx`，无法删除图层或直接在面板内切换 Tileset；在 `SceneViewport` 中左键点击无法直接绘制瓦片。
  2. 从资源面板拖放纹理或图集切片到 2D 场景视口时，落点按 3D XZ 平面 `(x, 0.5, z)` 投射而非 2D XY 平面 `(x, y, 0.0)`，且不支持 `"SpriteSlice"` 子资产直接生成带 `SliceName` 与 `px/ppu` 尺寸的精灵实体；误拖到已有 `Tilemap2D` 上还会覆盖组件贴图。
  3. `CameraComponent` 缺少 2D 平滑跟随（`PositionSmoothing`）、死区（`DeadzoneExtents`）、世界边界（`UseWorldLimits`、`LimitMin`、`LimitMax`）与震屏（`Trauma`）在离线 Schema、引擎反射与 `.ascene` v2 序列化中的统一暴露；相机画中画副标题硬编码为 `"FOV 55°"`。
  4. Prefab 实例点击 `revert_override` 无法从源 `.ascene` 预制体恢复原始属性。
- **修复后体验与 `S2D-01` 实测结果**：
  - 选中 `WorldTerrainTilemap` 自动弹出 `Tilemap Brushes` 抽屉，展示 `NeonTileset.png` 的 16 个科幻像素切片；切换 `Auto-Tile` 实时同步 UI 高亮与 `Tilemap2D/AutoTile` 属性，支持单步 Undo/Redo；左键刷涂、擦除、矩形填充、洪水填充与吸管全部贯通并实时同步 `aero_runtime_host`。
  - 从 `CyberAtlas.png` 拖放 `"EnergyCell"` 切片至视口，精准在 `Z = 0.0` 的 XY 平面生成挂载 `SpriteRenderer2D`（`TexturePath="textures/CyberAtlas.png"`、`SliceName="EnergyCell"`）的新实体。
  - 按 `T` 键激活 `gizmo_rect2d` 四角控制柄即可直观拉伸 2D 精灵与碰撞体尺寸；`MainCam2D` 的 `PositionSmoothing=12.5`、`LimitMin=-16,-8`、`LimitMax=32,14` 完整持久化写回 `NeonRuins.ascene`，相机 PiP 动态显示 `"Ortho 5.5m · 16:9"`。

### 2.2 角色二：2D 技术美术与动效师（2D Technical & Motion Artist）
- **核心任务**：制作像素级图集 `NeonTileset.png`（128×128）、角色与道具图集 `CyberAtlas.png`（256×128）、九宫格面板 `HudPanel9Slice.png`（64×64）、发光材质 `NeonGlow.amat`、5 段合成复古赛博音效 `.wav`，以及带双碰撞盒与状态机的矢量骨骼资产 `CyberKnight.amob`。
- **修复前痛点**：
  1. **材质检视器重置 Bug**：在检视器修改 `.amat` 的 `albedo`、`metallic`、`roughness`、`doubleSided`、`unlit` 并保存后，只要切换到其他资产再切回该 `.amat`，`SyncAssetInspectorToUi()` 未解析磁盘文件内容，导致 UI 滑杆与开关全部重置回默认值（`metallic=0`、`roughness=0.5`）。
  2. **纹理切片与音频波形失真**：Texture Inspector 未将 `.import` 中已有的网格行列与九宫格参数回填至输入框，`_texPpuBox` 按回车不生效；引擎渲染器未消费 `.import` 的 `filter=nearest` 与命名切片 UV / 九宫格边框；Audio Inspector 波形峰值硬编码为平直的 `0.35f`，不支持点击波形拖拽试听位置。
  3. **Motion Deck 功能断路**：新建空白 `.amob` 缺少添加动画片段（`+ Clip`）与状态机状态（`+ State`）的结构化 C++ 接口；洋葱皮按钮（`_btnMotionOnion`）与节点锁按钮未接线；时间轴 `SequencerEditorController` 缺少精灵轨、攻击盒窗口与脚本事件关键帧的删除/移动能力。
- **修复后体验与 `S2D-02` 实测结果**：
  - `HudPanel9Slice.png` 执行 `12,12,12,12` 九宫格切分并以 `filter=nearest, ppu=32` 保存 `.import`，引擎侧 `TextureLoader` 与 `WorldRenderer` 自动启用最近邻像素采样与 UV/9-Slice 映射。
  - `Slash.wav` 解析真实 16-bit RIFF/WAVE PCM 样本生成 64 段动态起伏包络并支持 `audio_preview_scrub`。
  - 修改材质 `metallic=0.72`、`roughness=0.18`、`doubleSided=true` 后切换至图集再切回材质，UI 控件数值 100% 保持（误差 `< 1e-4`）。
  - 在 Motion Deck 打开 `CyberKnight.amob`，层级树清晰呈现 `IK`、`BladeHitbox`（`Hitbox`）与 `BodyHurtbox`（`Hurtbox`）徽章，开启 `Onion Skin` 实时绘制前后帧半透明骨骼残影，点击 `+ Clip` / `+ State` 即可无损创建 `DashClip` 与 `Dash` 状态并支持完整撤销。

### 2.3 角色三：玩法与 AI 程序员（Gameplay & AI Programmer）
- **核心任务**：编写巡逻无人机状态图 `graphs/DroneAI.agraph`（`Patrol` / `Chase` / `Stunned`），以及 `KnightController.rs`、`DroneController.rs`、`EnergyCellPickup.rs` 三大核心玩法脚本（实现土狼时间跳跃、挥剑近战判定、击退受击、能量电池拾取、相机震屏与实时 HUD 文本/状态更新），并在 `ProjectSettings` 中配置输入映射与 2D 物理层。
- **修复前痛点**：
  1. **四处脚本桩代码分叉**：`apps/aero_studio/main.cpp`、`RuntimeSessionBridges.cpp`、`SessionPlayAndDebug.cpp`、`ProjectAotPackager.cpp` 各自维护不完整的 `Aero.Engine` 桩声明，且 `--lsp-stdio` 与 DAP 编译未注入 `__aero_behavior_sdk.rs`，导致 `import Aero.Behavior;` 的脚本在命令行 LSP 下误报编译错误。
  2. **2D 与 HUD 脚本 API 缺失**：引擎缺少精灵翻转（`SetSpriteFlip2D`）、动态切换图集切片（`SetSpriteSlice2D`）、变色闪烁（`SetSpriteColor2D`）、Z 轴旋转（`Get/SetEntityRotationZ`）、2D 近战盒体检测（`OverlapBox2DFirst`）以及脚本直驱 HUD（`SetHudText`/`GetHudText`/`SetHudVisible`/`SetHudState`）。
  3. **`.agraph` 钩子丢失**：`StateGraphDocument::EmitRealScriptCode()` 解析了 `on_enter` 与 `on_tick` 属性却未生成对应的钩子调用代码。
  4. **`ProjectSettings` 静态只读**：无法在 UI 内切换 `2D/3D` 默认渲染模式、`Deterministic/Box2D` 后端或增删 `InputMap` 与 `Physics Layers` 碰撞对。
- **修复后体验与 `S2D-03` 实测结果**：
  - `DroneAI.agraph` 编译生成的 `.g.rs` 完整包含 `OnEnterPatrol`、`OnTickPatrol`、`OnEnterChase`、`OnTickChase` 虚方法与状态切换派发逻辑，并自动同步至 LSP 虚拟编译单元。
  - `KnightController.rs` 在工作台内一键 `Save & HotReload` 0 诊断错误通过；通过标准 JSON-RPC 驱动 `aero_studio.exe --lsp-stdio` 打开 `KnightController.rs`，返回 **0 条错误诊断**。
  - 在全新交互式 `Project Settings` 模态窗中新增 `Dash -> [LeftShift, K]` 绑定、关闭 `Player <-> Enemy` 指定测试物理层碰撞并保存，`project.aeroproj` 磁盘 JSON 与运行时 `InputMap` 同步生效。

### 2.4 角色四：游戏 UI 与本地化设计师（Game UI & Localization Designer）
- **核心任务**：在 XAML Designer 4.0 中设计透明叠加层 `ui/CyberHud.xaml`（含内嵌 `MotionView` 动态头像、生命条 `HpBar`、能量计数 `CellsValueText`、连击徽章 `ComboBadge`、底部按键提示栏与居中通关横幅 `VictoryBanner`），配置 `CommonStates`（`Normal`/`LowHealth`/`Paused`/`Victory`）视觉状态组与 `sampledata/HudPreview.json` 设计期预览数据，并检验工作台中英双语（`en <-> zh`）切换体验。
- **修复前痛点**：
  1. 部分新增/既有工具栏提示、Tilemap 按钮、Motion 工具栏、ProjectSettings 字段与构建发布弹窗的 `LocText` / `BpLoc` 键名在 `ui/shell/*.rs` 与 `Language-en.xaml` / `Language-zh.xaml` 之间存在遗漏或键名不一致。
  2. 窗口预设菜单缺少 `UI Layout`（`layout_preset_ui`）入口，文档舞台顶栏未挂载分屏游戏视图（`_btnStageSplitGame`）与独立弹出窗口（`_btnStagePopOutGame`）按钮。
- **修复后体验与 `S2D-04` 实测结果**：
  - 从 `NeonRuins.ascene` 选中 `HudOverlayMount` 下钻（Drill-down）进入 `CyberHud.xaml`，面包屑清晰显示 `NeonRuins.ascene > CyberHud.xaml`（深度 2）；开启 `Live Backdrop`（`实时底图`）与 `HudPreview` 设计数据后，HUD 元素直接叠加在真实 2D 霓虹关卡底图之上，实时显示预览生命值与连击数据；切换 `Victory` 视觉状态后，通关横幅动画与青色高亮边框立即生效。
  - 对齐并校验 `Language-en.xaml` 与 `Language-zh.xaml` 全部 **663 个唯一本地化键（差集为 0）**；在 `en -> zh -> en` 动态切换过程中，菜单栏、层级树、资源浏览器、检视器与底部诊断台全部精准切换为简体中文，5 大核心停靠槽位（`hierarchy`、`project`、`document_stage`、`inspector`、`diagnostics/animation`）在 `1440×860` 窗口内严丝合缝、零越界、零重叠。

### 2.5 角色五：QA 测试与发布构建工程师（QA & Build Release Engineer）
- **核心任务**：在连接真实 `aero_runtime_host.exe` 的情况下执行 PIE 实机玩法测试（注入移动、跳跃、挥剑攻击输入，验证物理位移、道具拾取、HUD 实时刷新与大纲树 `Remote` 远程实体检视），随后通过 `Build & Publish Center` 一键导出独立可分发 Windows 游戏包 `CyberKnight.exe` + `cooked_assets/game.aeropak` 及 Native C++17 AOT 工程，并验证独立进程运行。
- **修复前痛点**：
  1. 无头自动化驱动器（`headless = true`）下默认禁止拉起外部 `aero_runtime_host.exe`，且外部 PIE 模式下 `SetGameInputAction` / `SetGameInputKey` 未转发至 `aero_runtime_host`，无头 `StepFrame` 也未驱动远程 `StepSingleFrame`。
  2. **跨进程管道单字节读取严重性能退化（Stage B QA 实测捕获）**：`ExternalProcessRuntimeBridge::SendRpcRequest` 使用 `ReadFile(hPipe, &ch, 1, ...)` 逐字节读取管道响应；在软件光栅化回退模式下，每帧 `poll_frame` 返回约 1.84 MB 十六进制 RGBA 图像数据，触发 184 万次内核态切换，导致单帧耗时高达 **9.85 秒**。
  3. **独立导出包缺资产与闪退**：`ProjectAotPackager` 未将纹理与动效的 `.import` 侧车文件打入 `game.aeropak`，且 `ResolveEntryAssetGuid` 错误地优先匹配 `startupXamlPath` 而忽略 `startupScenePath`；`PlayerMain.cpp` 在双击无参启动 `CyberKnight.exe` 时仅无头运行 2 帧便自动退出，窗口过程未转发键盘消息，且未将 `.aeropak` 内的贴图/切片/音效解包挂载至 `assetRootDir`。
- **修复后体验与 `S2D-05` 实测结果**：
  - 启用 `enable_runtime_host: true` 后，无头工作台自动发现并连接 `aero_runtime_host.exe`（支持 D3D11 SHM 共享纹理与 64 KB 块缓冲 IPC）；进入 PIE 后注入 `MoveRight` + `Jump` + `Attack`，`CyberKnightHero` 向右平滑加速移动并成功拾取 `EnergyCell_01`，游戏视口顶部 HUD 状态栏实时更新为 `[NORMAL] HP 100 / 100  CELLS 100`，Outliner 切换至 `Remote` 模式可实时检视全部 27 个运行期实体（含展开的子预制体节点）及帧耗时剖析直方图。
  - 通过 `Build & Publish Center` 一键导出 `export_win64/CyberKnight.exe` 与 `export_win64/cooked_assets/game.aeropak`（346,128 字节，二进制校验确认包含 `APAK` 魔数及 `CyberAtlas.png.import`、`NeonTileset.png.import`、`HudPanel9Slice.png.import`、`CyberKnight.amob.import` 全部侧车文件）。
  - 直接运行独立进程 `CyberKnight.exe --frames 30`，输出：
    `[AeroShip] Booted CyberKnight2D (ABI 2.0, 0 AOT functions, mode=PrebuiltPlayer, scene=NeonRuins, entities=27, pak_entries=27, frames=30, preset=PrebuiltPlayer)`，退出码 `0`；桌面无参启动默认进入可交互 Win32 游戏窗口并完整响应 WASD/方向键/空格/J 键游玩。

---

## 三、 全量问题台账与双仓源码修复定位（Before vs. After）

### 3.1 UI 面板有效性、交互便利性与一致性台账

| 编号 | 所属模块 | 源码位置 | 修复前现象（Before） | 修复后机制（After） | 状态 |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **UX-01** | Tilemap 调色盘 | `ui/shell/TilemapPalettePane.rs`<br>`src/editor/bindings/SessionCommands.cpp`<br>`src/editor/bindings/SessionAuthors.cpp` | `Auto-Tile` 按钮仅改前端局部布尔值；图层显隐忽略 `layerIdx`；无删除图层按钮与右键菜单；无法在面板内直接绑定 Tileset。 | 派发 `"tilemap_toggle_autotile"` 并通过 `HostSetTilemapAutoTile` 双向同步；补齐 Tileset 路径选择/拖放行（`"tilemap_set_tileset"`）、图层显隐/删除及右键菜单（透传 `extra.layerIdx`），支持 4-bit 邻接自动瓦片与 RLE64 存储。 | 已闭环 |
| **UX-02** | 场景视口瓦片刷涂 | `src/editor/bindings/SessionViewport.cpp` | 激活画笔工具后，在 `SceneViewport` 左键点击/拖拽无法在 Tilemap 上绘制瓦片。 | 实现 `ViewportNormToWorld2D` 屏幕坐标到 2D 网格 `(tx, ty)` 换算，支持画笔（含多格 Stamp）、橡皮擦、矩形填充、BFS 洪水填充与吸管取色，单笔合并 Undo 并实时同步运行时。 | 已闭环 |
| **UX-03** | 2D Rect Gizmo 与快捷键 | `ui/shell/ViewportPane.rs`<br>`src/editor/core/KeybindingRegistry.cpp`<br>`src/editor/bindings/SessionViewport.cpp` | 默认 Unity/UE 键位缺失 `Q`（选择）、`T`（2D 矩形工具）、`Ctrl+Shift+S`（全部保存）；`_btnRailRect2D` 未激活真实 2D 变形框。 | 默认键位补齐 `Q`/`T`/`Ctrl+S`/`Ctrl+Shift+S`；实现 `"gizmo_rect2d"` 渲染 2D 包围盒与四角控制柄（`CornerTL/TR/BL/BR`），拖拽直接缩放 `SpriteRenderer2D/Size`、`Collider2D/HalfExtents` 或 `Tilemap2D` 并支持 Undo。 | 已闭环 |
| **UX-04** | 视口方位球、PiP 与右键菜单 | `ui/shell/ViewportPane.rs`<br>`ui/shell/OutlinerPane.rs` | 方位球（Orientation Cube）点击无视角吸附；相机 PiP 固定显示 `"FOV 55°"`；混合项目下右键菜单隐藏 2D 创建项。 | 新增 6 轴点击命中测试派发 `"snap_camera_*"`；新增 `HostSetCameraPipSubtitle` 动态显示 `"Ortho 5.5m · 16:9"`；只要具备 `_capScene2D` 能力即展示全部 2D 实体创建项。 | 已闭环 |
| **UX-05** | 2D 跨面板拖放（DnD） | `src/editor/core/EditorDragDropService.cpp`<br>`src/editor/bindings/SessionCommands.cpp` | 2D 模式下视口拖放落点按 3D XZ `(x, 0.5, z)` 计算；不支持 `"SpriteSlice"` 拖放；拖放贴图会误覆盖 `Tilemap2D`；无法从 Outliner 拖实体到资源面板生成预制体。 | 2D 模式精准投影至 XY 平面 `(wx, wy, 0.0)`；支持 `"SpriteSlice"` 自动按 `px/ppu` 生成切片精灵；保护已有 `Tilemap2D`/`MeshRenderer3D`；打通 Outliner 实体拖入 `ContentDrawer` 提取 `.ascene` 预制体。 | 已闭环 |
| **UX-06** | Motion 与 Sequencer 编辑 | `ui/shell/MotionAndAnimationDeckPane.rs`<br>`src/editor/editors/MotionAuthoringController.cpp`<br>`src/editor/editors/SequencerEditorController.cpp` | 洋葱皮与节点锁定按钮未接线；空白 `.amob` 无法新增 Clip 或状态机 State；Sequencer 无法删除/移动精灵帧、碰撞盒窗口与事件帧。 | 接通 `"motion_toggle_onion_skin"`（渲染前后帧半透明残影）与 `"motion_toggle_node_lock"`；新增 CoW 可撤销 `AddClip`/`RemoveClip`/`AddStateMachine`/`AddState`/`RemoveState` 及 `+ Clip`/`+ State` 按钮与 `V/B/I/P/M/W/S/C` 快捷键；补齐 Sequencer 轨道关键帧增删改移。 | 已闭环 |
| **UX-07** | 控制台、舞台分屏与中英词典 | `ui/shell/ConsoleProfilerDebuggerPane.rs`<br>`ui/shell/DocumentStagePane.rs`<br>`ui/Language-{en,zh}.xaml` | 清空按钮仅清前端 UI 未清 C++ `consoleEntries_`；分屏/弹出按钮未挂载至播放控制栏；部分新增词条未对齐。 | 清空按钮同步派发 `"console_clear"`；`playPillRow` 挂载分屏与弹出按钮；`Window -> Layout Presets` 补齐 `UI Layout`；`Language-en.xaml` 与 `Language-zh.xaml` 全部 663 键 100% 校验对齐。 | 已闭环 |

### 3.2 组件、资产检视器与项目参数有效性台账

| 编号 | 所属模块 | 源码位置 | 修复前现象（Before） | 修复后机制（After） | 状态 |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **PRM-01** | `.amat` 材质检视器持久化 | `src/editor/bindings/SessionAssets.cpp` | 保存 `.amat` 修改后切走再切回，材质颜色、金属度、粗糙度与开关全部重置为硬编码默认值。 | `SyncAssetInspectorToUi()` 完整解析磁盘 `.amat` 键值对（含 `#RRGGBB`、PBR 浮点、渲染标志、贴图槽别名与 Shader 参数）并回填 UI。 | 已闭环 |
| **PRM-02** | Texture Slicer 与 Audio 波形 | `ui/shell/AssetInspectors.rs`<br>`src/editor/bindings/SessionAssets.cpp` | `.import` 网格/九宫格参数未回填 UI 输入框；WAV 波形固定为 `0.35f` 直线且无法拖拽进度。 | 新增 `HostSetTextureSlicerParams` 回填切片参数，支持 `_texPpuBox` 回车提交；解析真实 RIFF/WAVE PCM 计算 64 段归一化峰值并支持 `"audio_preview_scrub"`。 | 已闭环 |
| **PRM-03** | `ProjectSettings` 交互落盘 | `ui/shell/ShellMenusAndModals.rs`<br>`src/editor/bindings/SessionCommands.cpp` | 项目设置弹窗为静态文本展示，无法编辑渲染模式、2D 物理后端、启动 HUD、输入映射与物理层矩阵。 | 重构为交互式配置编辑器，打通 `"save_project_settings"`、`"proj_add_input_binding"`、`"proj_remove_input_binding"`、`"proj_set_physics_layer"` 读写 `project.aeroproj` 并同步运行时。 | 已闭环 |
| **PRM-04** | 信号连接与预制体覆写还原 | `src/editor/bindings/SessionCommands.cpp` | `"connect_signal"` 仅打印日志未写入节点；`"revert_override"` 未恢复源预制体属性值。 | `"connect_signal"` 以可撤销事务持久化至节点 `"Signals"` 卡；`"revert_override"` 与 `"prefab_revert_all"` 读取源 `.ascene` 精准还原属性并清理 override 标记。 | 已闭环 |
| **PRM-05** | 2D 新建项目模板 | `src/editor/project/ProjectManager.cpp` | `Platformer2D` 模板生成空壳或旧语法 `.agraph`（坐标格式不兼容）。 | 生成完整可运行 2D 初始场景（`Camera2D`、`GroundTilemap`、`PlayerHero`）与 `PlayerController2D.rs`，修复 `.agraph` `pos=40.0,40.0` 语法。 | 已闭环 |

### 3.3 双仓引擎完备性、脚本 SDK、IPC 性能与独立打包台账

| 编号 | 所属仓库与模块 | 源码位置 | 修复前现象（Before） | 修复后机制（After） | 状态 |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **ENG-01** | 18 项 2D 组件字段反射与序列化 | `AeroEngine`: `SceneDocument.hpp/.cpp`, `ComponentRegistry.cpp`<br>`AeroStudio`: `SchemaDocumentHost.cpp` | `CameraComponent`（平滑/死区/边界/震屏）、`SpriteRenderer2D`（`SliceName`/`PixelSnap`/`NineSliceBorders`）、`Tilemap2D`（行列/碰撞层）、`Collider2D`（`LayerMask`）、`RigidBody2D`（阻尼/弹性/摩擦）、`ParticleEmitter2D`（扩散角/尺寸/重力）存在双仓字段缺失或 `.ascene` 解析丢属性（含 `script.begin` 尾部引号残留、`[entity]` 行内 `active`/`locked` 未解析）。 | 双仓严格按统一字段名注册 Schema、属性反射与 `.ascene` v2 读写，修复 `script.begin` 引号剥离、行内 `active`/`locked`/`unique_name` 解析及 `Tilemap2D` 属性别名双向无损兼容。 | 已闭环 |
| **ENG-02** | `.import` 侧车运行时消费 | `AeroEngine`: `TextureLoader.hpp/.cpp`, `WorldRenderer.hpp/.cpp` | 引擎加载 PNG 时忽略同路径 `.import`，像素画被线性模糊，且无法按 `SliceName` 解析子图集 UV 或 9-Slice 边框。 | 实现按纹理路径缓存的 `.import` 解析器，`LightRhi` 支持 `filter=nearest` 与 `wrap=clamp`，自动将命名切片 `rect=x,y,w,h` 换算为 `uvRect` 并按 `ppu` 应用九宫格拉伸。 | 已闭环 |
| **ENG-03** | 单一真源脚本 SDK 与 `.agraph` 钩子 | `AeroStudio`: `EngineScriptSdkManifest.hpp`, `LanguageWorkbenchBridge.cpp`, `main.cpp`<br>`AeroEngine`: `EngineWorld.hpp/.cpp`, `aero_runtime_host/main.cpp` | 四端脚本桩不一致，CLI LSP 缺少 `Aero.Behavior`，缺少 2D 精灵/检测/HUD 脚本函数，`.agraph` 不生成 `OnEnter*`/`OnTick*` 代码。 | 建立单一真源 `EngineScriptSdkManifest.hpp`，双仓同步新增 10 项 `Aero.Engine` 2D/HUD API 与 `Aero.Behavior` 封装；`EngineWorld` 内置实时 HUD 状态表并同步至宿主渲染与遥测；修复 `.agraph` 虚方法钩子生成。 | 已闭环 |
| **ENG-04** | 跨进程 Named Pipe IPC 吞吐优化 | `AeroStudio`: `src/editor/bridge/RuntimeSessionBridges.cpp:1178` | **QA 集成实测发现**：`SendRpcRequest` 使用 1 字节 `ReadFile` 循环读取管道，软件渲染单帧 1.84 MB 响应需 184 万次系统调用（**~9.85 秒/帧**）。 | 升级为 64 KB 栈缓冲区批量 `ReadFile` + `std::memchr('\n')` 帧定界读取，单帧管道读取降至 **~1.5 ms**（**提速 >6,500×**），彻底消除软件渲染 PIE 卡顿。 | 已闭环 |
| **ENG-05** | 编译期跨层符号对齐 | `AeroStudio`: `src/editor/bindings/SessionCommands.cpp` | **QA 集成构建发现**：`file.save` 误用 `EditorContextMode::Code`，`mat_preview_shape` 误读不存在的 `payload.intVal`，以及 1 处 `[[nodiscard]]` 告警。 | 修正为 `EditorContextMode::Script`、`"graph_save_compile"` 与 `payload.GetExtraInt(...)`，实现全仓 `/W4` **0 错误 0 警告**构建。 | 已闭环 |
| **ENG-06** | 独立播放器窗口、键盘输入与 `.aeropak` 挂载 | `AeroEngine`: `src/engine/runtime/PlayerMain.cpp`<br>`AeroStudio`: `ProjectAotPackager.cpp`, `apps/aero_studio/main.cpp` | 导出包漏打 `.import` 侧车；入口 GUID 误优先取 XAML 而非启动场景；无参双击 `CyberKnight.exe` 跑 2 帧即退出，无键盘响应且读不到包内贴图/音效。 | `ProjectAotPackager` 自动打入全部关联 `.import` 侧车；`ResolveEntryAssetGuid` 优先解析 `startupScenePath`；`PlayerMain` 无参默认开启可交互 Win32 窗口、转发键盘事件、绑定 `.aeroproj` 输入动作，并将 `.aeropak` 资产解包缓存至 `%TEMP%/aero_player_vfs_<hash>` 注入 `assetRootDir`。 | 已闭环 |

---

## 四、 自动化测试门禁与真机验证结果

### 4.1 AeroEngine CTest 套件（Release, `/GR-` Zero-RTTI）
- 执行目录：`C:/Projects/AeroEngine/build`
- 通过率：**3 / 3 (100% PASS，总耗时 6.06s)**
  1. `engine_slim_no_rtti_tests` — **Passed** (2.29s)
  2. `engine_runtime_physics_audio_tests` — **Passed** (1.54s)
  3. `engine_ipc_host_tests` — **Passed** (2.22s)

### 4.2 AeroStudio CTest 套件（Release, Layer 1–4 全模块）
- 执行目录：`C:/Projects/AeroStudio/build`
- 通过率：**8 / 8 (100% PASS)**
  1. `foundation_and_schema_dom_tests` — **Passed** (0.34s)
  2. `editorkit_workbench_tests` — **Passed** (5.96s)
  3. `bridge_spi_and_ipc_host_tests` — **Passed**
  4. `authoring_controllers_tests` — **Passed** (0.80s)
  5. `debugger_aot_and_plugins_tests` — **Passed** (30.26s)
  6. `studio_workbench_e2e_tests` — **Passed** (253.40s)
  7. `motion_editor_c99_test` — **Passed** (0.08s)
  8. `motion_editor_live_patch_tests` — **Passed** (0.49s)

### 4.3 Unified Workbench E2E 测试矩阵（含新增 5 角色 `S2D` 套件）
- **全仓 Schema 静态校验**：**219 / 219 项规范全部通过（0 错误）**，所有测试均运行于 `%TEMP%/aerostudio_unified_e2e/` 隔离沙盒工作区并通过 `file_not_modified_in_repo` 仓库零污染哈希校验。
- **基线冒烟与回归套件**：
  - `INFRA-01`、`INFRA-02`（CLI 无头冒烟与驱动器探针渲染）— **2 / 2 PASS**
  - `T1-F01-01..05`（多资产标签页切换、脏标记与新建文档）— **5 / 5 PASS**
  - `T4-SCEN-03`（既有 `examples/2d_platformer` 2D 平台形态与分屏预览回归）— **1 / 1 PASS**
- **新增五大工作室角色旗舰套件（`tests/unified_workbench_e2e/specs/studio_2d_showcase/`）**：
  1. **`S2D-01_level_designer_tilemap_and_dnd.e2e.json`** — **PASS**：验证 `WorldTerrainTilemap` AutoTile 双向切换、新增/显隐图层、单元格刷涂与 Undo/Redo 精确往返、`CyberAtlas.png#EnergyCell` 在 2D XY 平面（`Z=0`）拖放生成实体，以及 `MainCam2D` 平滑跟随与世界边界落盘。
  2. **`S2D-02_artist_slicer_material_and_motion.e2e.json`** — **PASS**：验证 `NeonTileset.png` 16 切片与 `HudPanel9Slice.png` 九宫格 `.import` 往返、`Slash.wav` 真实动态 PCM 波形峰值、`.amat` 材质跨资产重选不重置（`metallic=0.72`、`roughness=0.18` 保持），以及 `CyberKnight.amob` 双碰撞盒、洋葱皮、`+ Clip` 与 `+ State`。
  3. **`S2D-03_programmer_script_graph_and_settings.e2e.json`** — **PASS**：验证 `DroneAI.agraph` 发射 `OnEnterPatrol`/`OnTickPatrol`、`KnightController.rs` 热重载与 `--lsp-stdio` 0 编译错误，以及 `ProjectSettings` 新增 `Dash` 绑定与物理层开关持久化。
  4. **`S2D-04_ui_designer_xaml_hud_and_i18n.e2e.json`** — **PASS**：验证 `CyberHud.xaml` 下钻面包屑、`Live Backdrop`、`HudPreview.json` 设计数据、`Victory` VSM 状态切换，以及 `en <-> zh` 双语词典 663 键对齐与 5 槽位无重叠布局。
  5. **`S2D-05_qa_pie_combat_and_standalone_export.e2e.json`** — **PASS**：验证连接真实 `aero_runtime_host.exe` 执行 PIE（注入 `MoveRight`/`Jump`/`Attack` 产生真实向右物理位移与电池拾取 HUD 同步、切换 `Remote` 大纲树）、一键导出 `CyberKnight.exe` + `cooked_assets/game.aeropak`（含全部 `.import` 侧车）及 Native AOT 烘焙，并实机执行 `CyberKnight.exe --frames 30` 验证 `entities=27, pak_entries=27` 且退出码为 `0`。

---

## 五、 下一阶段演进建议（Next-Phase Roadmap）

1. **软件回退帧共享内存直传（Zero-Hex-Encode SHM Frame Blit）**：
   当前 D3D11 后端已支持零拷贝 DXGI 共享纹理，而纯软件光栅化（`--rhi-backend sw`）仍通过 Named Pipe JSON 传输十六进制编码 RGBA 字符串。虽然本次将管道读取升级为 64 KB 块缓冲后已将单帧读取耗时从 9.85s 压降至 ~1.5ms，后续可在 `SharedMemoryProtocol` 中开辟一块固定大小的双缓冲 RGBA 帧槽位，彻底省去软件模式下的 Hex 编解码与内存拷贝开销。
2. **Tilemap 47-Tile Blob / Wang 完整地形集与碰撞多边形合并**：
   当前已打通实用的 4-bit 四向邻接（`N/E/S/W` 16 态）AutoTile 掩码与单格碰撞烘焙；下一阶段可扩展支持 8 邻域 47-Tile Blob 角落过渡规则，并在 `EngineWorld` 物理初始化时将相邻实心瓦片行合并为连续长条 Box Collider，进一步降低超大型银河恶魔城地图的碰撞体数量与内边卡脚概率。
3. **XAML Designer VSM 状态预览“瞬时终态 / 动画播放”双模式开关**：
   当前在设计器中切换 VSM 状态（如 `Victory`）会按 Storyboard 定义的 `Duration`（如 `0.25s`）平滑插值过渡，动态观感自然；建议在 VSM 面板旁增加“直达终态（Snap to End）”小开关，方便 UI 设计师在静态截图与像素级对齐时无需等待过渡帧即可检查 `100%` 终态样式。
4. **2D 动画帧序列（Sprite Sheet -> `.amob` / `.aseq`）一键生成向导**：
   在 Texture Inspector 完成多帧角色 Sprite Sheet 切分后，可在切片列表顶部提供“一键生成 `.aseq` 帧动画轨道”快捷动作，让像素美术从切图到角色跑跳帧动画预览缩短至一次点击。
