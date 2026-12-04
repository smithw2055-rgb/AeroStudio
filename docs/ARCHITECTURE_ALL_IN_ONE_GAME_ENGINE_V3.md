# AeroStudio + AeroEngine 深度审查与 2D/3D 全平台游戏引擎总体架构蓝图（v3.0）

- **文档状态**：Architecture Blueprint v3.0（已完成全栈代码审计与 10 项核心架构决策对齐）
- **覆盖仓库**：
  - `C:/Projects/AeroStudio`（自举硬件加速全能游戏研发工作台）
  - `C:/Projects/AeroEngine`（零 RTTI `/GR-` 跨平台 2D/3D 游戏引擎内核与守护宿主）
  - `C:/Projects/AeroGUI2`（稳定冻结基线：7 后端硬件 UI、XAML 编译器与 AeroMotion 运行时）
  - `C:/Projects/RealScript` & `C:/Projects/RealScript-GamePack`（VM / StencilJIT / C++17 AOT / 确定性 Gameplay 与并行 ECS）
- **核心愿景**：打造一款**对标 Godot 4 易用性与完整度，同时具备工业界独一档原生重度游戏 UI（XAML 4.0）+ 骨骼/矢量交互动效（AeroMotion `.amob/.riv`）+ 零 JIT 跨全端原生编译（RealScript C++17 `/GR-` AOT）差异化壁垒**的 All-in-One 精品独立游戏编辑器与 2D/3D 引擎底座。

---

## 0. 架构对齐决议总表（Design Decisions Ledger）

| 编号 | 决策域 | 敲定方案 |
| :--- | :--- | :--- |
| **D1** | **产品定位与品类上限** | **精品独立游戏与中重度 2D + 风格化中轻量 3D 一体化引擎**（对标 Godot 4，放大 XAML UI + AeroMotion 动效 + RealScript AOT 王牌优势）。 |
| **D2** | **编辑器 ↔ 引擎融合拓扑** | **纯跨进程守护架构（对标 Stingray / FrostEd）**：编辑态与 Play 态均运行在由编辑器自动拉起、看门狗守护的 `aero_runtime_host` 进程中，以**无锁共享内存 RingBuffer + DXGI/跨端共享纹理**替代现有逐行阻塞式 JSON-RPC。 |
| **D3** | **场景真值与组件底座** | **编译期反射 Schema + Sparse-Set 连续组件池**：废除硬编码 `EntityRecord` 的 16 个 `std::optional`，统一双端 `.ascene` v2 格式，支持共享内存按字段偏移 $O(1)$ 二进制 Patch，并 100% 接通 `RealScript-GamePack` 现成生命周期、协程与 ECS。 |
| **D4** | **工作台交互与视口设计器** | **保留文档舞台面包屑下钻**，移除 `SessionViewport.cpp` CPU 软件画线，升级为 **`AeroGUI2` 纯硬件矢量 Gizmo 叠加层 + PIE `Remote` 实时场景树 / `F8` 自由巡检相机 + `.glb`/图集一等子资产直拖 + `Ctrl+P` 全局命令面板**。 |
| **D5** | **玩法逻辑与节点图分工** | **强类型代码主力 + 领域专用图**：构建人体工学 `Behavior` 脚本基类 API（`self.transform`、`GetComponent<T>()`、`[Export]`、`Instantiate`、`async` 协程）；`.agraph` 专注做深 **HFSM 分层状态机 + 带黑板/装饰器的行为树 BT + 多后端 ShaderGraph**，不做通用逻辑蓝图。 |
| **D6** | **底层第三方依赖原则** | **核心架构自研 + 后端插件化兼容精选 MIT `/GR-` 工业库**：抽离 `IPhysics2D/3D` 与 `IAudioBackend`，保留纯自研确定性轻量后端支持 RSBS 时间回溯，同时内嵌/挂载 `Box2D v3`、`Jolt Physics`、原生 `WASAPI/WebAudio/AAudio/CoreAudio + stb_vorbis`。 |
| **D7** | **2D 引擎框架规格** | **纯 2D 高速管线 + HD-2D 空间混排双修**：建设 `SpriteBatch2D`/Y-Sort、Wang/Bitmask AutoTile、`CharacterBody2D` 斜坡/单向平台、2D 光影粒子；将 `.amob` 打通为带逐帧骨骼 `Hitbox/Hurtbox` 物理判定的 `MotionActor2D` 及可挂入 3D 空间的 `MotionActor3D`/`Sprite3D`。 |
| **D8** | **3D 引擎框架规格** | **现代化轻量 Forward+ HDR 多 Pass 管线**：持久化 GPU VBO/IBO/Instancing/压缩纹理、IBL 环境反射 + 卡通着色 Toon + CSM 级联阴影 + Bloom/SSAO/色调映射/FXAA 后处理，以及 glTF 切线/GPU 骨骼蒙皮/混合树与轻量 `NavMesh`。 |
| **D9** | **资产烘焙与发布矩阵** | **双模一键导出 + 桌面/Web/移动端全覆盖**：日常试玩走对标 Godot 的**预编译 `aero_player` 秒级封包**（免装 C++ 编译器）；正式发行走**离线资产烘焙 + C++17 `/GR-` Native AOT**；同步覆盖 **Windows / Linux / macOS + WebAssembly + iOS / Android**。 |
| **D10** | **跨端图形 RHI 与输入收敛** | **保持 `AeroGUI2` 稳定冻结基线零侵入**，在 `AeroEngine` 构建独立句柄式跨端 `EngineRHI`（`D3D11` 编辑器零拷贝 + `WebGPU/WebGL2` WASM + `Metal` + `Vulkan`），扩展离线多目标着色器烘焙器输出 `HLSL/WGSL/MSL/SPIR-V/ESSL300`，补齐多点触控/手柄与 `GamePack` WASM 构建。 |

---

## 1. 游戏开发者视角：现状深度代码审查与工业界对标

### 1.1 现有底座的核心技术壁垒（必须继承并放大的长板）
1. **同级自研引擎罕见的工业级 UI 与动效工作流**：
   - [XamlDesignerController.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/editors/XamlDesignerController.hpp) 已具备对标 Blend / Noesis Studio 的盒模型视觉树双向同步、Grid 行列轨道切分、四边锚点链、流式容器插槽预览、VSM 视觉状态机与样本数据合成；
   - [MotionAuthoringController.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/editors/MotionAuthoringController.hpp) 原生支持 Rive `.riv` 导入编译为 64B 对齐 `.amob`，具备 C99 CoW 零分配实时拖拽补丁、弹簧曲线、分层状态机以及骨骼绑定的 `Hitbox / Hurtbox / Trigger` 判定框数据。
2. **极其宝贵却尚未在引擎侧激活的底层宝库（`RealScript-GamePack`）**：
   - 走查 [GameScripting.h](file:///c:/Projects/RealScript-GamePack/include/realscript/game/GameScripting.h#L1655-L1677) 与 [GameplayScripting.h](file:///c:/Projects/RealScript-GamePack/include/realscript/game/GameplayScripting.h#L70-L182) 发现，`SceneScriptRuntime` **早已实现**了完整的 `OnCreate / OnStart / OnEnable / OnDisable / OnUpdate / OnFixedUpdate / OnLateUpdate / OnDestroy / OnValidate`、2D/3D `OnCollision / OnTrigger` 三态回调、绑定世代句柄自动取消的 `FiberScheduler` 协程、`GameplayHost` 确定性定时器/序列/事件总线以及 Track-B 并行列式 ECS。
3. **成熟的工程安全网与多后端 UI 基线**：
   - `AeroStudio` 拥有完整的 `EditorTransactionBus`、128-bit GUID 双向依赖图谱 [AssetDatabase.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/assets/AssetDatabase.hpp)、指令预算沙箱插件系统 [EditorPluginRegistry.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/plugins/EditorPluginRegistry.hpp) 与时间旅行快照对比 [FrameProfilerAndRewind.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/profiler/FrameProfilerAndRewind.hpp)；
   - [AeroGUI2/CMakeLists.txt](file:///c:/Projects/AeroGUI2/CMakeLists.txt#L18-L37) 已原生支持 `D3D11/D3D12/Vulkan/Metal/OpenGL/WebGL2/WebGPU`、`EMSCRIPTEN` 构建、`BC1..BC7/ASTC` 压缩纹理格式与 `aero-shader-baker`。

### 1.2 六大架构断层与核心痛点审计（精确到源码定位）

| 痛点维度 | 现状源码定位 | 游戏开发者实际遭遇的阻碍 |
| :--- | :--- | :--- |
| **1. 双端 `.ascene` 场景模型分裂** | [SchemaDocumentHost.cpp](file:///c:/Projects/AeroStudio/src/editor/bridge/SchemaDocumentHost.cpp#L793-L819) vs [SceneDocument.hpp](file:///c:/Projects/AeroEngine/include/aero_engine/world/SceneDocument.hpp#L318-L345) | 编辑器保存写出 `version=2`（`card.add` + `prop.<Card>.<Key>` 字符串表，且结构增删每次整表深拷贝 `std::vector<NodeRecord>`），而引擎端 `SceneDocument` 仍是硬编码 16 个 `std::optional` 字段的 `v1` 格式，连 `UiDocumentMount` 和 `MotionScene` 都不认识，双端往返即丢数据。 |
| **2. All-in-One 开箱运行体验断裂** | [SessionLifecycle.cpp](file:///c:/Projects/AeroStudio/src/editor/bindings/SessionLifecycle.cpp#L1063-L1077) & [RuntimeSessionBridges.cpp](file:///c:/Projects/AeroStudio/src/editor/bridge/RuntimeSessionBridges.cpp#L550-L552) | 示例工程 `.aeroproj` 默认 `runtimeExecutable: ""` 时不会自动托管引擎进程，视口退化为 [SessionViewport.cpp](file:///c:/Projects/AeroStudio/src/editor/bindings/SessionViewport.cpp#L84-L250) 近 2000 行的 CPU 软件像素画线；连内置 `StandaloneUiPreviewRunner` 也硬编码了 `RequestedBackend::Software` 每帧 CPU 拷像素。 |
| **3. 阻塞式 IPC 与简陋宿主实现** | [aero_runtime_host/main.cpp](file:///c:/Projects/AeroEngine/apps/aero_runtime_host/main.cpp#L506-L655) & `L766-L786` | 逐行阻塞式 JSON-RPC 每次调用强制 `FlushFileBuffers`；帧逻辑被塞在 `poll_frame` RPC 内顺带步进 `1/60s`；`hot_reload_xaml` 仅把文本存进成员变量未刷新游戏 HUD；拖入任意资产固定在假坐标生成方块。 |
| **4. 脚本 API 停留在“裸 ID 钩子”时代** | [Player2D.rs](file:///c:/Projects/AeroStudio/examples/2d_platformer/scripts/Player2D.rs#L14-L18) & [EngineWorld.hpp](file:///c:/Projects/AeroEngine/include/aero_engine/runtime/EngineWorld.hpp#L140-L208) | 写移动逻辑竟需硬编码 `TranslateEntity(3, ...)`；`EngineWorld` 自建全局 `thread_local` 静态函数表，未能把 `RealScript-GamePack` 强大的 `SceneScriptRuntime` 组件检索、物理回调、异步协程暴露成直观的面向对象/组件 API。 |
| **5. 2D 引擎能力停留在 Demo 级** | [SceneDocument.hpp](file:///c:/Projects/AeroEngine/include/aero_engine/world/SceneDocument.hpp#L107-L191) & [DeterministicPhysics.cpp](file:///c:/Projects/AeroEngine/src/engine/physics/DeterministicPhysics.cpp#L167-L200) | Sprite 不消费 `.import` 切片与九宫格、无合批与 Y-Sort；Tilemap 无 AutoTile 与分块碰撞合并；2D 物理仅有 $O(N^2)$ 无旋转 AABB/圆，缺失平台动作游戏命脉 `CharacterBody2D (MoveAndSlide)`；王牌 `.amob` 无法作为场景角色入场战斗。 |
| **6. 3D 渲染、音频与真机打包未闭环** | [LightRhi.hpp](file:///c:/Projects/AeroEngine/include/aero_engine/rhi/LightRhi.hpp#L215-L227) & [ProjectAotPackager.cpp](file:///c:/Projects/AeroStudio/src/editor/publish/ProjectAotPackager.cpp#L200-L230) | `LightRhi` 每帧直传 CPU 顶点数组指针、无持久化 VBO/Instancing；ShaderGraph 仅输出 `GLSL 330` 在 D3D11 下失效；glTF 无切线与骨骼蒙皮；无 IBL/CSM/HDR 后处理；音频仅支持全量内存 WAV + `winmm`；`main_ship.cpp` 校验 `.aeropak` 后直接 `return 0`，未能产出真正可玩的游戏程序。 |

### 1.3 与主流专业引擎能力对标矩阵

| 核心维度 | Unity URP / 2D | Godot 4.4 | AeroStudio + AeroEngine (现状 v0.2) | Aero v3.0 目标态 |
| :--- | :--- | :--- | :--- | :--- |
| **原生游戏 UI / HUD 设计器** | UI Toolkit（弱动画）/ UGUI | Control 节点（基础） | **XAML 4.0 + VSM + SampleData（领先）** | **保持代差优势，直通游戏内 HUD 与 3D 世界空间 UI** |
| **交互矢量/骨骼动效（Rive 级）** | 需第三方插件 | 基础 AnimationPlayer | **内置 `.riv/.amob` C99 LivePatch（领先）** | **打通 `MotionActor2D/3D` + 逐帧骨骼 Hitbox 物理判定** |
| **编辑器 ↔ 引擎崩溃隔离** | 同进程（C++ 崩则全崩） | 编辑同进程 / Play 独立进程 | 跨进程但手动配置、阻塞 JSON-RPC | **全自动守护宿主 + 共享内存 RingBuffer + 崩溃百毫秒自愈** |
| **2D 动作/平台/瓦片工作流** | Tilemap RuleTile + Box2D | TileSet Terrain + `MoveAndSlide` | 基础网格涂色 + $O(N^2)$ AABB | **`SpriteBatch2D` + AutoTile + `CharacterBody2D` + 确定性/Box2D 双后端** |
| **3D 风格化与轻量 PBR 管线** | URP Forward+ | Forward+ / Compatibility + Jolt | 即时 CPU 顶点上传 + 单阴影无 IBL | **跨端句柄式 `EngineRHI` + IBL/Toon/CSM/HDR 后处理 + GPU 蒙皮 + Jolt** |
| **脚本执行与全平台免 JIT 发布** | C# IL2CPP（构建极慢） | GDScript（慢）/ C#（WASM 受限） | **RealScript VM/JIT/C++17 AOT（空壳打包）** | **秒级 Player 模板封包 + 秒级增量 C++17 `/GR-` AOT 通吃 PC/WASM/iOS/Android** |

---

## 2. All-in-One 跨进程守护工作台优化设计（Workbench & Daemon 2.0）

### 2.1 自动守护进程管理与崩溃无感自愈（Zero-Config Daemon Supervisor）
彻底消除手动填写 `runtimeExecutable` 的割裂体验：
1. **开箱自动发现与拉起**：`StudioWorkbenchSession::OpenProject` 检测到项目具备 `scene2d` 或 `scene3d` 能力时，若 `.aeroproj` 未指定自定义宿主，自动按优先级查找并拉起随编辑器分发的官方 `aero_runtime_host`（同目录 -> `../AeroEngine/build/...` -> SDK 目录）。
2. **双世界隔离在单守护进程内高效切换**：
   - `EditWorld`：常驻响应编辑器的场景编辑、笔刷绘制、射线落点求交与副视口资产预览（材质球、GLB 模型、图集预览）；
   - `PlayWorld`：点击 `▶ Play` 时在守护进程内克隆当前二进制快照启动独立固定步长（Fixed-Tick）与渲染循环，支持随时切换回 `EditWorld` 对比或通过 `Remote` 模式检视运行态。
3. **崩溃百毫秒级无感热恢复（FrostEd / Stingray 级容错）**：
   - 编辑器内置 `RuntimeDaemonWatchdog` 监听子进程句柄；一旦引擎因极端原生插件/着色器/物理异常退出，编辑器文档真值 **0 丢失**，状态栏弹出非阻塞黄色徽章并在 **<150ms** 内自动重启 `aero_runtime_host`、重绑共享内存与 DXGI 共享纹理、全量重放当前 `SceneDocument` 快照与相机视角。

### 2.2 IPC 2.0：无锁共享内存指令环 + 双缓冲共享纹理协议

废除高开销的逐行阻塞式 JSON-RPC 帧轮询，拆分为**高频数据面（Shared Memory）**与**低频控制面（Async Named Pipe / Unix Socket RPC）**：

```mermaid
flowchart LR
    subgraph STUDIO["AeroStudio 主进程（UI 硬件渲染 + 唯一编辑态真值）"]
        DOM["Unified SceneModel v2<br/>增量 Undo/Redo 事务栈"]
        SHM_TX["SPSC Command RingBuffer<br/>(Studio -> Host, 4MB)"]
        SHM_RX["SPSC Telemetry RingBuffer<br/>(Host -> Studio, 2MB)"]
        GIZMO["AeroGUI2 硬件矢量操纵层<br/>2D/3D Gizmo + 多边形顶点 + PiP"]
    end

    subgraph HOST["aero_runtime_host 守护进程（/GR- 引擎内核）"]
        LOOP["独立高精度 Frame Loop<br/>按需休眠 / Play 60~144Hz"]
        POOL["Sparse-Set 组件池<br/>EditWorld / PlayWorld"]
        RHI["EngineRHI (D3D11 / Metal / VK)<br/>双缓冲共享纹理 Slot 0/1 + R32G32_UINT ID 缓冲"]
    end

    DOM -->|"O(1) 二进制字段偏移 Patch<br/>/ 瓦片块流式涂刷 (<0.02ms)"| SHM_TX
    SHM_TX -->|"Win32 Event / Futex 唤醒"| LOOP
    LOOP --> POOL
    POOL --> RHI
    RHI -->|"DXGI NTHANDLE / IOSurface<br/>零拷贝 GPU 采样"| GIZMO
    RHI -->|"帧头 ViewProj + 选中包围盒 +<br/>PIE Remote 实体快照 + Profiler"| SHM_RX
    SHM_RX --> GIZMO
```

#### 核心共享内存二进制契约（C++17 `/GR-` 64 字节缓存行对齐）

```cpp
namespace aero_bridge::shm {

enum class ShmOpCode : std::uint16_t {
    Noop               = 0,
    ResizeViewport     = 1, // { channelId, width, height, dpiScale }
    CameraInput        = 2, // { mode, dx, dy, wheel, moveMask, dt }
    CreateEntity       = 3, // { entityId, parentId, archetypeFlags, nameUtf8... }
    DestroyEntity      = 4, // { entityId }
    ReparentEntity     = 5, // { entityId, newParentId, keepWorldTransform }
    AddComponent       = 6, // { entityId, componentTypeId }
    RemoveComponent    = 7, // { entityId, componentTypeId }
    PatchFieldBinary   = 8, // { entityId, componentTypeId, fieldOffset, byteSize, rawBytes... }
    PaintTileChunk     = 9, // { entityId, layerIdx, chunkX, chunkY, cellCount, tileIds... }
    PreviewGizmoTrs    = 10,// { count, [entityId, worldPos[3], worldQuat[4], worldScale[3]]... }
    AssetDragUpdate    = 11,// { assetGuid, normX, normY, snapFlags, snapStep }
    TransportControl   = 12,// { Play / Pause / Step / Stop / EjectCamera / SetTimeScale }
};

struct alignas(64) ShmSharedHeader {
    std::uint32_t magic = 0x4D485341u; // "ASHM"
    std::uint32_t version = 1u;
    // Studio -> Host SPSC Ring offsets
    std::atomic<std::uint32_t> cmdWriteOffset{0};
    std::atomic<std::uint32_t> cmdReadOffset{0};
    // Host -> Studio SPSC Telemetry Ring offsets
    std::atomic<std::uint32_t> telWriteOffset{0};
    std::atomic<std::uint32_t> telReadOffset{0};
    // Atomic latest published GPU frame slot (0 or 1) + 192B ViewportFrameMetadata
    std::atomic<std::uint64_t> publishedFrameRev{0};
    std::atomic<std::uint32_t> activeSharedTexSlot{0};
    std::uint64_t sharedNtHandles[2]{0, 0}; // Double-buffered main viewport
    std::uint64_t pipNtHandle = 0;          // 320x180 Camera PiP / Inspector preview
    float viewMatrix[16]{};
    float projMatrix[16]{};
    float selectionPivotWorld[3]{};
    float selectionWorldAabbMin[3]{};
    float selectionWorldAabbMax[3]{};
    float raycastDragHitWorld[3]{};         // Real-time surface hit for ghost asset drop
    float raycastDragHitNormal[3]{0, 1, 0};
};

} // namespace aero_bridge::shm
```

### 2.3 工作台与关卡设计器专业化升级（对标 Godot 4 + Blend）
1. **彻底清退 CPU 软件画线，落地 100% `AeroGUI2` 硬件矢量叠加层**：
   - 删除 [SessionViewport.cpp](file:///c:/Projects/AeroStudio/src/editor/bindings/SessionViewport.cpp) 中 `DrawRgbaLine / FillRgbaConvexQuad` 等近 2000 行软件像素绘制代码；同时将 `StandaloneUiPreviewRunner` 从 `RequestedBackend::Software` 升级为硬件离屏 RenderTarget 直出；
   - 在 `ViewportPane.rs` 的 `GizmoRenderCallback (DrawingContext)` 中读取共享内存 `ShmSharedHeader` 的最新 `viewMatrix / projMatrix`，直接由 GPU 绘制抗锯齿三轴/平面平移旋转缩放手柄、多选包围盒、吸附距离标尺、2D `PolygonCollider2D` 顶点增删拖拽控制柄以及选中 `Camera` 时的右下角 **320×180 实时画中画（Camera PiP）**。
2. **PIE `Local / Remote` 双态实时大纲与 `F8` 自由巡检相机**：
   - 点击 `Play` 后，左侧 Outliner 顶栏出现 **`[Local | Remote]`** 切换胶囊（对标 Godot 4）：切至 `Remote` 时通过遥测环流式展示 `PlayWorld` 中所有包含 `Instantiate` 动态生成的实体、实时查看/热改任意组件与脚本变量、实时高亮当前激活的 HFSM 状态机与行为树节点；
   - 顶栏增加 **`Eject Camera (F8)`**：不暂停游戏模拟即可脱离玩家主相机，用编辑器自由飞行相机绕场检查背面穿模、碰撞框、物理接触点与 AI 寻路网格。
3. **Content Drawer 子资产一等公民化与 `Ctrl+P` 全局命令面板**：
   - 导入 `.glb/.gltf` 自动在资源抽屉展开子级 `Mesh`、`Skeleton`、`AnimationClip`、`Material` 虚拟节点；导入含切片的 `.png` 自动展开 `SpriteSlice` 卡片，支持直接拖入 2D/3D 视口（利用 `raycastDragHitWorld` 贴合地形/网格表面法线生成真实模型或精灵虚影，不再硬编码生成方块）；
   - 新增 `Ctrl+P`（快速跳转任意场景/XAML/脚本/切片/节点）与 `Ctrl+Shift+P`（全局搜索执行 `EditorCommandBus` 命令与插件动作）。

---

## 3. 统一场景真值、Sparse-Set 组件底座与 Gameplay 脚本框架

### 3.1 编译期零 RTTI 反射注册表与统一 `.ascene` v2 契约

在 `AeroEngine`（或公共头文件层）定义零 RTTI 兼容的静态组件元数据表，使引擎与编辑器**永远共享同一份组件定义**：

```cpp
namespace aero_engine::ecs {

using ComponentTypeId = std::uint32_t; // Deterministic FNV-1a hash of canonical typeId

struct FieldDescriptor {
    const char* name;           // e.g. "Position", "OrthoHalfHeight"
    const char* label;
    std::uint8_t fieldKind;     // Bool, Int, Float, Vec2, Vec3, Quat, ColorHDR, AssetGuid, EntityRef, BlobChunk
    std::uint16_t byteOffset;   // offsetof(CompStruct, member) -> enables O(1) memcpy from ShmPatchFieldBinary!
    std::uint16_t byteSize;
    double minVal = -1e9;
    double maxVal = 1e9;
    double step = 0.1;
    const char* unit = "";
    const char* visibleWhen = "";
    const char* assetFilterExt = "";
    const char* enumCsv = "";
};

struct ComponentTypeDesc {
    ComponentTypeId typeId;
    const char* canonicalName;  // e.g. "Transform3D", "SpriteRenderer2D", "MotionActor2D", "UiDocumentMount"
    const char* displayName;
    const char* category;
    const char* iconKey;
    std::uint32_t structSize;
    std::uint16_t structAlign;
    bool removable = true;
    const FieldDescriptor* fields;
    std::uint32_t fieldCount;

    void (*constructDefault)(void* dst) noexcept;
    void (*destruct)(void* dst) noexcept;
    void (*serializeText)(const void* src, TextWriter& out);
    bool (*deserializeText)(void* dst, TextReader& in);
};

} // namespace aero_engine::ecs
```

- **统一 `.ascene` v2 规范**：
  - 编辑器侧 `SchemaDocumentModel` 与引擎侧 `WorldSerializer` 读写 100% 相同的 `.ascene` v2 文本（支持 Git 友好的行级 Diff 与可选 OFPA 单实体分片目录 `entities/<guid>.aent`）；
  - 针对 `Tilemap` 瓦片矩阵、多边形顶点等大数据字段引入 `BlobChunk`（紧凑 RLE + Base64 行），避免写出几万个逗号分隔数字；
  - 废除 `SchemaSnapshotCommand` 整表深拷贝，升级为细粒度增量事务（`CreateNodeCmd`、`DeleteSubtreeCmd`、`AttachCardCmd`、`PatchFieldCmd`），万级实体场景下创建/删除节点零卡顿。

### 3.2 Sparse-Set 连续组件池（`WorldRegistry`）
彻底替换原 [SceneDocument.hpp](file:///c:/Projects/AeroEngine/include/aero_engine/world/SceneDocument.hpp#L318-L345) 的 `EntityRecord` 巨型结构体与每帧 `Flatten()` 拷贝：
- **世代实体句柄**：`EntityHandle { uint32_t index; uint32_t generation; }`（与 `RealScript-GamePack` 的 `GenerationalEntityHandle` 1:1 映射，悬挂引用安全判空）；
- **紧凑连续池 `SparseSetPool<T>`**：每种组件拥有独立的 `sparse[entityIndex] -> denseIndex`、`denseEntities[]` 与连续对齐的 `denseComponents[]` 数组；
  - 渲染系统直接线性遍历 `MeshRenderer3DPool` / `SpriteRenderer2DPool`，CPU L1/L2 缓存命中率提升数倍；
  - 层级变换系统采用**拓扑深度排序的扁平 `TransformHierarchyPool`**（父节点永远排在子节点之前，单遍顺序扫描即可完成全场景 `WorldMatrix` 更新，彻底告别递归树遍历与 `FlattenedEntity` 拷贝）；
  - **Prefab 嵌套与变体（Prefab Variants）**：运行时直接将 `.aprefab` 编译缓存为紧凑的二进制实体模板块（`CompiledPrefabBlob`），`Instantiate(prefab)` 通过连续内存块拷贝 + 引用重映射在微秒级生成整棵子树。

### 3.3 激活 `RealScript-GamePack`：人体工学 `Behavior` 脚本 API 与领域专用图

告别 `TranslateEntity(3, ...)`，在 `Aero.Engine` 标准脚本模块中提供强类型组件化面向对象 API，底层零开销桥接至 `RealScript::SceneScriptRuntime` 与 `SparseSetPool`：

```csharp
// 新一代 AeroEngine RealScript 标准玩法脚本范式（对比旧版 Player2D.rs）
module Platformer;

import Aero.Engine;
import Aero.Math;

public class PlayerController : Behavior {
    [Export, Range(1.0, 20.0)]
    public float MoveSpeed = 6.5f;

    [Export, Range(5.0, 30.0)]
    public float JumpImpulse = 13.0f;

    [Export]
    public PrefabRef HitSparkPrefab;

    private CharacterBody2D _body;
    private MotionActor2D _motion;

    public override void OnAwake() {
        this._body = this.GetComponent<CharacterBody2D>();
        this._motion = this.GetComponent<MotionActor2D>();
    }

    public override void OnFixedUpdate(float fixedDt) {
        Vec2 input = Input.GetAxis2D("Move");
        Vec2 vel = this._body.Velocity;
        vel.X = input.X * this.MoveSpeed;

        if (this._body.IsOnFloor() && Input.IsActionJustPressed("Jump")) {
            vel.Y = this.JumpImpulse;
            this._motion.FireTrigger("Jump");
            Audio.Play2D("audio/Jump.ogg", this.Transform.Position2D, 0.85f);
        }

        this._body.Velocity = vel;
        this._body.MoveAndSlide();
        this._motion.SetFloat("SpeedX", Math.Abs(vel.X));
    }

    public override async Task OnTriggerEnter2D(Collider2D other) {
        if (other.Entity.InGroup("Coins")) {
            World.Instantiate(this.HitSparkPrefab, other.Entity.Transform.WorldPosition);
            other.Entity.Destroy();
            // 原生协程（实体销毁时由 GenerationalEntityHandle 自动安全取消！）
            await Time.DelaySeconds(0.15f);
            Signals.Emit(this.Entity, "CoinCollected", 1);
        }
    }
}
```

- **领域专用图（`.agraph`）深度升级**：
  1. **HFSM 分层状态机**：支持嵌套子状态机（Sub-State Machine）、AnyState 全局中断转换、多条件布尔/浮点表达式守卫、`OnEnter / OnUpdate / OnFixedUpdate / OnExit` 完整钩子；
  2. **AI 行为树（BT 2.0）**：引入强类型 `.ablackboard` 黑板资产，补齐 `Sequence / Selector / Parallel` 组合节点、`Inverter / Repeater / Cooldown / TimeLimit / BlackboardObserver（中止低优分支）` 装饰器节点，确定性编译为 `.g.rs`（天然享受 C++17 AOT 编译加速！）；
  3. **多后端 ShaderGraph 2.0**：详见第 5.1 节，从 9 个玩具节点扩充至 45+ 工业标准节点，并打通多平台着色器生成。

---

## 4. 2D 与 HD-2D 引擎框架完整设计（对标 Godot 4 2D + AeroMotion 差异化）

### 4.1 高吞吐纯 2D 渲染与光影管线
1. **动态合批渲染器（`SpriteBatch2D`）**：
   - 基于环形动态顶点缓冲（Transient Upload Ring）与 64-bit 排序键 `(SortingLayer:8 | OrderInLayer:16 | MaterialShaderId:12 | TextureAtlasId:12 | YSortFixed:16)` 自动合批，单帧万级弹幕/精灵仅需极少 DrawCall；
   - 原生对接 [SpriteSheetSlicer.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/editors/SpriteSheetSlicer.hpp) 的 `.import` 边车元数据，支持图集子区域 UV、自定义 `Pivot` 锚点、`FlipX / FlipY`、**九宫格拉伸（9-Slice Sprite）**与像素完美对齐（Pixel Snap）。
2. **`TileSet` 资产与分块 `Tilemap2D` 2.0**：
   - 独立 `.atileset` 资产：支持为每个瓦片配置物理碰撞多边形、单向平台标记、导航层权重、帧动画瓦片，以及 **3×3 Bitmask / Wang Corner-Edge 自动地形规则（AutoTile）**；
   - 运行时按 **`16×16` Chunk** 划分网格：编辑器刷瓦片时仅通过 `ShmOpCode::PaintTileChunk` 重建单个脏 Chunk 的静态顶点缓冲与**边缘合并复合碰撞体（Composite Edge/Polygon Collider）**，消除逐格遍历与接缝卡脚（Internal Edge Ghost Collision）问题。
3. **2D 光影、相机与粒子系统**：
   - **2D 光照 Pass**：支持带法线贴图（Normal Map）响应的 `PointLight2D / DirectionalLight2D / FreeformLight2D`，以及基于 `LightOccluder2D` 多边形投影的 2D 软硬阴影；
   - **`Camera2D` 专业控制器**：内置平滑阻尼跟随（Damping）、前瞻偏移（Look-Ahead）、死区框（Deadzone）、关卡世界边界限制（Limit Bounds）、像素整倍缩放模式与创伤震屏（Trauma Shake）；
   - **`ParticleEmitter2D`**：支持环形缓冲 CPU/GPU 双模式 2D 粒子（发射形状、速度/颜色/缩放生命周期曲线、图集序列帧动画、子发射器）。

### 4.2 王牌融合：`AeroMotion (.amob / .riv)` 入场成为 `MotionActor2D` 与 `MotionActor3D`
将原本仅用于 UI 的 `AeroMotion` 升级为整个引擎最具辨识度的**核心游戏角色/特效底座**：

```mermaid
flowchart TB
    RIV["美术源文件 (.riv) / 编辑器自制 (.amob)"] --> CTRL["MotionAuthoringController<br/>骨骼 / 网格变形 / 状态机 / 弹簧 / 帧事件 / Hitbox"]
    CTRL -->|"64B 对齐二进制"| AMOB["Cooked .amob 资产"]
    AMOB --> MA2D["MotionActor2D<br/>2D 世界空间矢量/网格骨骼合批渲染"]
    AMOB --> MA3D["MotionActor3D / WorldSpaceUI<br/>3D 场景 HD-2D 混排 (Billboard / 3D 透视面片)"]
    MA2D -->|"逐帧解算骨骼世界矩阵"| HIT["自动同步 Hitbox / Hurtbox / Trigger<br/>至 IPhysicsWorld2D 攻防判定层"]
    HIT -->|"OnHitboxOverlap / MotionEvent"| RS["RealScript Behavior 脚本回调"]
```

- **帧同步攻防判定闭环**：动作游戏开发者在 `MotionAuthoringController` 时间轴上摆好的武器挥砍 `Hitbox` 与受击 `Hurtbox`，在 `EngineWorld::StepFixed` 中直接由 `.amob` 状态机求值出当前帧世界 OBB/Circle/Capsule 并喂入 `IPhysicsWorld2D`，零手写代码即可精准触发格斗/横版动作判定与帧事件（刀光特效、音效点）。
- **HD-2D 空间混排**：支持 `Sprite3D`、`MotionActor3D` 与交互式 `UiDocumentMount (WorldSpace3DQuad)` 直接置入 3D 透视/正交场景，参与 3D 深度遮挡、3D 阴影投射、法线受光与 3D 鼠标射线穿透交互（完美支撑《八方旅人》/《咩咩启示录》式 2D+3D 混排画风及世界内全息战术面板）。

### 4.3 模块化 `IPhysicsWorld2D` 与 `CharacterBody2D`
- **抽离 `IPhysicsWorld2D` 纯虚后端接口（`/GR-`）**：
  1. **内置确定性轻量后端（`AeroDeterministic2D`）**：将原 $O(N^2)$ 升级为 **动态松散 BVH / Spatial Hash 宽相** + **AABB / OBB / Circle / Capsule2D / ConvexPolygon2D / TilemapChain** SAT 窄相 + 线性扫掠 **CCD**，保留 100% 跨平台位级确定性 `CaptureState / StateHash`（无缝服务于编辑器时间回溯调试与帧同步联机游戏）；
  2. **工业刚体后端（`Box2D v3` C11 后端）**：项目设置可一键切换至内嵌的 MIT `Box2D v3`（SIMD 加速），解锁铰链/弹簧/绳索/马达关节（Joints）、大规模刚体堆叠睡眠岛与高阶连续碰撞。
- **一等公民 `CharacterBody2D`（动作游戏灵魂组件）**：
  - 提供对标 Godot 4 的确定性 `MoveAndSlide()` 与 `MoveAndCollide()`：内置地面最大爬坡角（`MaxSlopeAngle`）、下坡贴地吸附（`FloorSnapLength`）、台阶自动跨越、移动平台速度继承、单向平台穿透（`OneWayCollision`）以及 `IsOnFloor() / IsOnWall() / IsOnCeiling() / GetFloorNormal()` 状态查询。

---

## 5. 3D 引擎框架与全平台（PC / WebAssembly / iOS / Android）收敛设计

### 5.1 零侵入 `AeroGUI2` 的跨端句柄式 `EngineRHI` 与多目标着色器管线

严格遵守 **`AeroGUI2` 稳定冻结基线不解冻修改** 的工程红线，在 `AeroEngine` 内部替换旧版即时指针式 `LightRhi`，建设面向全平台的轻量句柄式 **`EngineRHI`**：

| 目标平台 | `EngineRHI` 图形后端 | 与 `AeroStudio` / 游戏内 `AeroGUI2` 合成方式 | 纹理压缩格式 |
| :--- | :--- | :--- | :--- |
| **Windows 桌面 / 守护宿主** | **`D3D11`**（预留 D3D12） | 编辑态 `DXGI_SHARED_RESOURCE` 双缓冲零拷贝；运行态共享同一 `ID3D11Device*` 直绘 UI 叠加层 | `BC1 / BC3 / BC5 / BC6H / BC7` |
| **macOS / iOS** | **`Metal`** | 编辑态 `IOSurface` 共享纹理；真机共享同一 `MTLDevice` / `MTLTexture` 句柄（`WrapExternalTexture`） | `ASTC 4x4 / 6x6`（macOS 兼容 BCn） |
| **Linux / SteamDeck / Android** | **`Vulkan 1.1+`**（Android 保底 `GLES 3.0`） | 共享 `VkImage` / External Memory FD 零拷贝接入 `VulkanRenderDevice` | Desktop `BCn` / Android `ASTC` & `ETC2` |
| **WebAssembly（浏览器）** | **`WebGPU`**（降级保底 **`WebGL2`**） | Emscripten 下共享同一个 `WGPUDevice` / `WebGL2RenderingContext` 零拷贝合成游戏画面与 XAML HUD | KTX2 (`BasisU` 运行时秒级转码 BCn/ASTC/ETC2) |

#### `EngineRHI` 核心句柄资源模型（彻底消灭每帧传 CPU 顶点指针）
- **强类型世代句柄**：`RhiBufferHandle`（Static/Dynamic Vertex、Index、Uniform/Constant、Instance、BonePalette Buffer）、`RhiTextureHandle`（2D / TextureArray / Cubemap / DepthStencil）、`RhiPipelineHandle`、`RhiRenderPassHandle`；
- **多目标着色器编译器（`AeroShaderCompiler`）**：
  - 升级 `.agraph (domain="shader")`，扩充至 **45+ 节点**（新增 `SampleTexture2D`、`NormalUnpack`、`Triplanar`、`Fresnel`、`Voronoi/SimplexNoise`、`Panner/Rotator`、`VertexOffset`、`DepthFade`、`ToonRamp` 等）；
  - 基于统一类型化着色器 AST（复用并扩展 `AeroGUI2/tools/aero_shader_baker` 思路），离线/热重载一键生成 **`HLSL SM5.0` + `WGSL` + `MSL` + `ESSL 300` + `GLSL/SPIR-V`**，打通 Windows D3D11 视口实时预览与 Web/移动端真机运行。

### 5.2 风格化与轻量 PBR Forward+ HDR 3D 渲染管线
面向独立游戏最常用的写实轻量 PBR 与二次元/风格化渲染，构建高性价比的 **5-Stage HDR 渲染流水线**：

```mermaid
flowchart LR
    CULL["Stage 0: 视锥剔除 &<br/>排序/GPU Instancing 分桶"] --> SHADOW["Stage 1: Shadow Pass<br/>2~3 级联 CSM 方向光 +<br/>聚光灯阴影图集"]
    SHADOW --> DEPTH["Stage 2: Depth/Normal Prepass<br/>(可选：供 SSAO / 卡通深度法线描边 / 软粒子)"]
    DEPTH --> OPAQUE["Stage 3: HDR Forward Pass (RGBA16F)<br/>PBR + IBL 环境光 / Toon 阶梯着色 +<br/>天空盒 + 3D 骨骼蒙皮网格"]
    OPAQUE --> TRANS["Stage 4: Transparent & Mix Pass<br/>Alpha 混合网格 + MotionActor3D +<br/>WorldSpaceUI + 3D 粒子"]
    TRANS --> POST["Stage 5: Post-Processing Stack<br/>Dual-Kawase Bloom + SSAO/描边 +<br/>体积雾 + ACES/AgX 色调映射 + FXAA"]
```

- **内置双核心表面着色模型（Surface Shading Models）**：
  1. **`StandardPBR`**：Metallic-Roughness + 法线贴图（MikkTSpace 切线）+ 自发光 HDR + AO + **IBL 环境光（支持全景 `.hdr` 自动预积分生成 Irradiance 漫反射球谐与 GGX 多级 Mip 镜面反射 Cubemap，彻底解决当前金属材质死黑问题）**；
  2. **`StylizedToon`（独立游戏高频刚需）**：支持 Ramp 色阶贴图、阴影冷暖色偏移、边缘光（Rim Light）、各向异性高光与基于法线/深度不连续性的屏幕空间/背面外扩描边（Outline）。

### 5.3 3D 角色动画、物理、寻路、音频与全平台输入
1. **glTF 2.0 全特性导入与 `Animator3D`**：
   - 升级 [GltfLoader.hpp](file:///c:/Projects/AeroEngine/include/aero_engine/assets/GltfLoader.hpp) 解析切线（缺失时自动计算 MikkTSpace）、骨骼层级（`Skins` / `InverseBindMatrices`）、顶点关节权重（`JOINTS_0 / WEIGHTS_0`）、Morph Targets 表情混合与多条 `AnimationClip`；
   - 新增 **`Animator3D` 组件**：支持 GPU 矩阵调色板蒙皮（单网格最多 128~256 根骨骼，WebGL2 自动回退 Uniform/纹理骨骼表）、跨剪辑平滑 Cross-Fade、1D/2D 移动混合树（BlendSpace）、上下半身骨骼遮罩（Avatar Mask）、武器挂点（`BoneAttachment3D`）与简易双骨脚步/手部 IK。
2. **模块化 `IPhysicsWorld3D`（内置确定性 + `Jolt Physics`）与 `NavMesh`**：
   - 保留轻量确定性 3D 后端用于简单触发器与回溯测试；默认生产级 3D 物理集成零 RTTI `/GR-` 友好的 **`Jolt Physics`**（完美编译至 PC、iOS/Android 与 Emscripten WASM SIMD！），完整获得旋转 `Box (OBB) / Sphere / Capsule / Cylinder / ConvexHull / StaticTriangleMesh / HeightField`、布娃娃（Ragdoll）、车辆/铰链约束与工业级 **`CharacterVirtual (CharacterBody3D)`**（楼梯步进、斜坡防滑、推箱交互）；
   - 内置轻量体素化 **`NavMesh` 烘焙与 A* + Funnel 路径平滑 + RVO 局部避障**（`NavAgent2D / NavAgent3D`），编辑器视口原生叠加半透明蓝色可行走网格预览。
3. **跨平台低延迟音频引擎（`IAudioBackend`）**：
   - 淘汰老旧高延迟 `winmm`，按平台挂载轻量原生后端：Windows **`WASAPI`**、macOS/iOS **`CoreAudio`**、Android **`AAudio`**、WebAssembly **`WebAudio Worklet`**；
   - 格式层除无损 PCM `.wav` 外，内嵌零依赖 `stb_vorbis` + 超轻量 `QOA` 解码器，支持背景音乐 `.ogg` **环形缓冲流式解码（内存占用 <64KB）**、分层混音总线（Master / BGM / SFX / Voice / UI 闪避 Ducking）、3D 距离衰减曲线与多普勒效应。
4. **跨端统一输入系统（`InputSystem 2.0`）**：
   - 扩展 [EngineWorld.hpp](file:///c:/Projects/AeroEngine/include/aero_engine/runtime/EngineWorld.hpp#L66-L111) 的 `InputMap`，将键盘鼠标、**标准双摇杆手柄（XInput / Gamepad API / 震动反馈）**、**移动端多点触控（TouchId / Phase / Pinch / Swipe）** 统一抽象为 `InputAction`（数字/模拟量）与 `InputAxis2D`；
   - 提供官方 `AeroGUI2` 移动端自适应 **XAML 虚拟摇杆与技能按键控件包（`Aero.UI.MobileControls`）**，触控事件可直接零代码驱动同一套 `Input.GetAxis2D("Move")`，实现一套玩法脚本横跨 PC 键鼠手柄与手机/网页触屏！

---

## 6. 离线资产烘焙与双模全平台发布管线（Cooker & Dual-Mode Exporter）

重构 [ProjectAotPackager.cpp](file:///c:/Projects/AeroStudio/src/editor/publish/ProjectAotPackager.cpp)，彻底消灭“空壳 `return 0`”打包，建立工业级双轨分发闭环：

```mermaid
flowchart TB
    PROJ["项目源工程 (.aeroproj)<br/>.ascene / .xaml / .amob / .rs / .agraph / .glb / .png / .ogg"] --> REACH["可达性依赖剪枝<br/>(AssetDatabase Reachability Graph)"]
    REACH --> COOK["多平台增量离线烘焙器 (AssetCooker)<br/>• PNG/HDR -> BCn / ASTC / KTX2<br/>• GLB -> 二进制 .amesh / .askel / .aclip<br/>• XAML -> .axb 二进制流 + Shader -> 多端字节码包"]
    COOK --> PAK["确定性虚拟文件系统包 (game.aeropak v2)<br/>支持 64B 对齐零拷贝 mmap & 分包流式加载"]

    PAK --> MODE_A["模式 A：秒级预编译模板封包 (<2s，免装 C++ 编译器)<br/>直接拼接官方预编译 aero_player 模板<br/>(Win / Mac / Linux / Android APK / Web WASM Shell)"]
    PAK --> MODE_B["模式 B：真·C++17 /GR- Native AOT 独立发行构建<br/>RealScript MIR 死代码剪枝 -> 生成 C++17 AOT 源码<br/>链接 AeroEngine + AeroGUI2 + AotRuntime<br/>(MSVC / Clang / Xcode / Android NDK / Emscripten WASM)"]
```

- **修复真实独立游戏入口（`AeroRuntimeAppMain`）**：
  - 抽取统一的跨平台运行时启动器库 `AeroEngine::PlayerMain`：自动挂载 `game.aeropak` VFS -> 初始化当前平台窗口与 `EngineRHI` + 同设备 `AeroGUI2` 宿主 -> 载入 `startupScenePath` 至 `EngineWorld` 并通过 `GamePackBridge` 绑定 `startupXamlPath` 游戏 HUD -> 运行固定物理步长 + 帧率自适应渲染与音频混音主循环；
  - **WebAssembly 与 iOS 合规零 JIT 优势**：由于 iOS 与浏览器 WASM 均严禁运行时动态可执行内存（JIT），`RealScript` 独有的 **C++17 `/GR-` AOT** 可直接经由 `em++ (Emscripten)` 与 `Xcode Clang` 编译为 100% 原生机器码 / 高速 WASM 指令，同时兼顾包体小巧与媲美手写 C++ 的执行性能（同步打通 `RealScript-GamePack` 的 `EMSCRIPTEN` CMake 构建开关）。

---

## 7. M1–M4 渐进式演进路线图与可验证里程碑

每个里程碑均遵循**“垂直切片闭环、不破坏现有 CTest 测试集、每步可实机运行验收”**原则：

### M1：底座贯通与真机闭环（P0 · 地基阶段）
- **核心目标**：彻底解决当前双仓割裂、阻塞 IPC、硬编码 `EntityRecord`、裸 ID 脚本与空壳打包五大阻塞性地基问题。
- **关键改造清单**：
  1. **统一反射与组件池**：在 `AeroEngine` 落地 `/GR-` 编译期 `ComponentTypeDesc` 注册表、`SparseSetPool<T>`、`EntityHandle` 与统一 `.ascene` v2 编解码器；同步改造 `AeroStudio` 的 `SchemaDocumentModel` 为细粒度增量 Undo 命令并与 v2 格式 100% 对齐；
  2. **自动守护宿主 + 共享内存 IPC 2.0**：实现 `ShmSharedHeader` 无锁双环队列与 `RuntimeDaemonWatchdog`；`OpenProject` 自动发现并托管 `aero_runtime_host`，支持守护进程独立帧循环、崩溃百毫秒自愈重放与游戏内 XAML HUD 实时热重载；
  3. **激活 `RealScript-GamePack` 与 `Behavior` API**：打通 `SceneScriptRuntime` 全生命周期（`OnAwake/OnFixedUpdate/OnCollision/OnTrigger`）、协程、`GameplayHost` 与强类型 `Aero.Engine` `Behavior` 基类（重构 `examples/2d_platformer` 与 `3d_physics_playground` 消除硬编码 ID）；
  4. **真机双模桌面打包**：新增 `AeroEngine::PlayerMain`，修复 `ProjectAotPackager` 同时支持“秒级 `aero_player.exe` 模板封包”与“真·链接 `AeroEngine` 的 C++17 `/GR-` AOT 可玩独立游戏构建”。
- **验收门禁**：打开任意示例工程零配置即见 60~144Hz DXGI 零拷贝视口；拖动属性滑条延迟 `<0.5ms`；杀掉 `aero_runtime_host` 进程编辑器无损并在 150ms 内自动恢复画面；一键导出 EXE 可独立运行完整物理、渲染与交互 HUD。

### M2：编辑器工作台与关卡设计器专业化（P1 · 工具链打磨）
- **核心目标**：将视口操纵、运行态调优与子资产工作流提升至 Godot 4 / Unity 水准。
- **关键改造清单**：
  1. 清理 [SessionViewport.cpp](file:///c:/Projects/AeroStudio/src/editor/bindings/SessionViewport.cpp) 软件画线与 `StandaloneUiPreviewRunner` 软件光栅，全面切换为 `AeroGUI2` 硬件矢量叠加层（多选世界/局部 TRS Gizmo、表面法线吸附、2D 多边形碰撞体手柄、Camera PiP 画中画）；
  2. 落地 PIE **`[Local | Remote]` 实时场景树切换**与 **`F8 Eject` 自由观察相机**，支持运行态实时检视动态实例、物理状态与 HFSM/BT 激活节点高亮；
  3. Content Drawer 支持 `.glb`（子网格/骨骼/动画）与 `.png`（图集切片）一等子资产展开直拖视口（带真实射线表面虚影预览）；新增 `Ctrl+P / Ctrl+Shift+P` 全局快速打开与命令面板；
  4. 升级 `.agraph` 中的 **HFSM 分层状态机**与带 `.ablackboard` 的 **AI 行为树 2.0**。
- **验收门禁**：4K / 200% DPI 下视口矢量 Gizmo 锐利丝滑、空载 CPU 保持 `0.0%`；PIE 运行中切换 `Remote` 可实时观察并修改刚 `Instantiate` 出的实体属性。

### M3：2D 与 HD-2D 游戏引擎框架完备化（P1 · 2D 精品游戏生产力）
- **核心目标**：具备直接研发商业级横版动作、银河城、肉鸽弹幕与 HD-2D 混排游戏的全套生产力。
- **关键改造清单**：
  1. 落地 `SpriteBatch2D`（图集切片、九宫格、SortingLayer + Y-Sort）、`.atileset`（Wang/Bitmask AutoTile + `16×16` Chunk 脏网格与边缘合并碰撞体）、`Camera2D`、2D 法线光照阴影与 `ParticleEmitter2D`；
  2. 将 `.amob / .riv` 接入 `AeroEngine` 成为 **`MotionActor2D`**（逐帧解算骨骼 `Hitbox/Hurtbox/Trigger` 注入 2D 物理）与 **`MotionActor3D / Sprite3D / WorldSpaceUI`**（3D 空间深度遮挡与射线交互混排）；
  3. 落地 `IPhysicsWorld2D`（升级自研确定性 BVH+SAT+CCD 后端，并集成可选 `Box2D v3` 后端）以及平台跳跃核心组件 **`CharacterBody2D (MoveAndSlide)`**。
- **验收门禁**：同屏 10,000 个动态合批精灵稳定 `>120 FPS`；使用 `.amob` 角色 + AutoTile 瓦片 + `CharacterBody2D` 完成包含斜坡、单向平台、受击帧判定的完整横版动作关卡切片与 HD-2D 混排关卡切片。

### M4：3D Forward+ 管线与 WebAssembly / 移动端全平台闭环（P2 · 3D 与跨端扩展）
- **核心目标**：完成现代化风格化/PBR 3D 管线建设，并打通 PC + WebAssembly + iOS/Android 一套工程全端发布。
- **关键改造清单**：
  1. 建设跨平台句柄式 **`EngineRHI`**（`D3D11` + `WebGPU/WebGL2` + `Metal` + `Vulkan`）与 **45+ 节点多目标 `AeroShaderCompiler`**（生成 `HLSL / WGSL / MSL / SPIR-V / ESSL300`）；
  2. 落地 5-Stage HDR 3D 管线（视锥剔除、GPU Instancing、2~3 级 CSM 阴影、IBL 漫反射/高光预积分、`StandardPBR + StylizedToon` 双材质、Bloom + SSAO/描边 + ACES/AgX + FXAA 后处理）；
  3. 扩充 `GltfLoader` 支持切线、GPU 骨骼蒙皮与动画剪辑，落地 `Animator3D`（混合树/遮罩/挂点/双骨 IK）、`IPhysics3D`（集成 `/GR-` `Jolt Physics` + `CharacterBody3D`）与轻量体素 `NavMesh`；
  4. 落地跨端低延迟音频 `IAudioBackend`（WASAPI / WebAudio / CoreAudio / AAudio + `.ogg` 流式解码）、`InputSystem 2.0`（手柄 + 多点触控 + `Aero.UI.MobileControls` 虚拟摇杆），开启 `RealScript-GamePack` `EMSCRIPTEN` 构建并提供离线 `AssetCooker`（BCn/ASTC/KTX2）与 WASM/Android/iOS 导出模板。
- **验收门禁**：同一份 2D/3D 项目无需修改业务代码，即可一键烘焙导出为 Windows 原生 AOT EXE、浏览器 60FPS `WebGPU/WebGL2` WASM 网页版以及移动端触控运行包。
