# AeroStudio 引擎剥离架构设计文档（Workbench / Runtime Decoupling）

- **文档状态**：Architecture Proposal v1.0
- **适用工程**：`AeroStudio` / `AeroGUI2` / `RealScript`
- **核心目标**：将内置 2D/3D 游戏引擎（`aero_engine`）从 `AeroStudio` 主体中彻底解耦剥离，使 `AeroStudio` 聚焦为**纯硬件加速的自举型项目研发工作台（UI / 脚本 / 动画 / 图表 / 资产打包 IDE）**，并通过标准化跨进程/插件桥接协议挂载任意外部游戏引擎运行时。

> [!IMPORTANT]
> 剥离 `aero_engine` 后，`AeroStudio` 本体不再包含任何自研 3D RHI 或 CPU 软光栅视口（`LightRhiTarget`），**100% 渲染负载直接由 `AeroGUI2::IRenderDevice` 原生多硬件后端（Windows 默认 `D3D11`，可选 `D3D12 / Vulkan / Metal / OpenGL / WebGPU`）承担**，从架构根源消除 CPU 视口软光栅与像素回读开销。

---

## 1. 架构愿景与工业界对标

现代工业级工具链普遍采用 **“纯数据/UI 工作台（Workbench） + 外部运行时宿主（Runtime Host）”** 的物理隔离架构：

| 工业界标杆 | 工作台（Editor / Studio）职责 | 运行时（Engine Runtime）关系 |
| :--- | :--- | :--- |
| **Noesis Studio / Blend** | 专注 XAML 视觉树、盒模型布局、VSM 状态机、Storyboard 动画、ViewModel 样本数据绑定 | 宿主引擎无关；产出的 XAML/资源包可嵌入 Unreal、Unity、自研 C++ 引擎或桌面应用 |
| **Autodesk Stingray / Bitsquid** | 纯编辑器外壳（Docking、资产库、Undo 事务总线、Schema 属性面板、节点图） | 引擎作为独立进程运行，通过 JSON-RPC 通信并借由共享 GPU 纹理将画面嵌入编辑器视口 |
| **Frostbite (`FrostEd`)** | 数据驱动的资产与关卡/UI 编排前端 | 后端渲染与模拟运行在隔离的 Runtime 进程中，Runtime 崩溃绝不波及未保存的编辑器状态 |

`AeroStudio` 将融合 **Noesis Studio（原生硬件 XAML 设计器） + VS Code/Rider（RealScript LSP/DAP/AOT） + Stingray（可选跨进程共享纹理视口桥接）** 的优势，形成职责纯粹、边界清晰的工业级工作台。

---

## 2. 剥离后的三层仓库与模块拓扑

```mermaid
flowchart TB
    subgraph SDK["底层基础 SDK（独立预编译仓）"]
        AG["AeroGUI2<br/>D3D11 / D3D12 / Vulkan / Metal / GL<br/>XamlReader + CompilerV3 + Docking"]
        RS["RealScript<br/>VM + StencilJIT + LSP + DAP + C++17 AOT"]
    end

    subgraph STUDIO["AeroStudio 主仓（零游戏引擎依赖 · 纯硬件 UI 渲染）"]
        CORE["aero_studio_foundation<br/>CommandBus / TransactionBus / AssetDatabase<br/>ProjectHub / AutoSave / Validator / Keybindings"]
        AUTH["aero_studio_authoring<br/>XamlDesignerController / Storyboard / VSM<br/>LanguageWorkbenchBridge / VisualGraphController"]
        SPI["aero_studio_bridge（新增解耦契约层）<br/>IViewportSurfaceBridge / IDocumentTreeProvider<br/>ISchemaInspectorProvider / IRuntimeSessionBridge"]
        SHELL["aero_studio_shell & aero_studio.exe<br/>StudioShell.xaml + ui/shell/*.rs<br/>EditorPluginRegistry + TearOffWindowManager"]
    end

    subgraph EXT["外部引擎运行时（独立仓 / 插件 / 第三方引擎）"]
        AE["AeroEngine Runtime Host（独立进程或插件）<br/>WorldRenderer + Physics + Audio + EngineWorld"]
        THIRD["第三方宿主应用 / Unreal / Unity / 自研 C++ 引擎<br/>集成 AeroGUI2 + RealScript Runtime"]
    end

    AG --> CORE
    RS --> CORE
    CORE --> AUTH
    CORE --> SPI
    AUTH --> SHELL
    SPI --> SHELL
    SPI <-->|"IPC JSON-RPC + TCP DAP<br/>+ DXGI Shared Texture"| AE
    SPI <-->|"Hot-Reload / DAP / .aeropak"| THIRD
```

### 2.1 `AeroStudio` 内部目录重组规划

```text
AeroStudio/
├── CMakeLists.txt                     # 移除 aero_engine Target；仅链接 AeroGUI2 + RealScript
├── apps/aero_studio/main.cpp          # 默认 RequestedBackend::Auto -> Windows D3D11 硬件直通
├── include/aero_studio/
│   ├── core/                          # CommandBus, TransactionBus, AssetDatabase, AutoSave, Validator
│   ├── bridge/                        # [新增] 引擎无关扩展契约 (SPI)
│   │   ├── IViewportSurfaceBridge.hpp # 外部 GPU 共享纹理视口与输入转发接口
│   │   ├── ISchemaInspector.hpp       # Schema 驱动的通用对象树与属性反射契约
│   │   ├── IRuntimeSessionBridge.hpp  # 外部进程 Play/Pause/Stop、热重载与 DAP 生命周期契约
│   │   └── IAssetPreviewProvider.hpp  # 按扩展名注册的自定义资产预览器与导出器
│   ├── editors/                       # XamlDesigner, VisualGraph, Timeline（移除 Tilemap/Material 强耦合）
│   ├── lang/                          # LanguageWorkbenchBridge (RealScript / C# LSP)
│   ├── debug/                         # ScriptDebuggerSession (TCP DAP Client/Host)
│   ├── plugins/                       # EditorPluginRegistry（清理 WorldRenderer.hpp 头文件污染）
│   └── bindings/                      # StudioWorkbenchSession（仅依赖 core + bridge + editors）
└── ui/
    ├── StudioShell.xaml
    └── shell/                         # 模块化自举 UI 面板 (CodeAndXamlPane, XamlInspectorPane 等)
```

---

## 3. 现有代码耦合审计与剥离处置表

通过对当前工程代码的静态依赖梳理，所有与 `aero_engine` 相关的耦合点均集中且可平滑替换：

| 当前文件 / 模块 | 现有 `aero_engine` 耦合内容 | 剥离后处置方案 |
| :--- | :--- | :--- |
| [CMakeLists.txt](file:///c:/Projects/AeroStudio/CMakeLists.txt#L55-L87) | 编译 `aero_engine` 静态库并 `PUBLIC` 链接进 `aero_studio_core` | 移出至独立 `AeroEngine` 仓库；`AeroStudio` 仅链接 `AeroGUI::aerogui_app`、`aerogui_compiler` 与 `RealScript::*` |
| [EditorPluginRegistry.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/plugins/EditorPluginRegistry.hpp#L3) | 顶部 `#include "aero_engine/render/WorldRenderer.hpp"` 及 `GizmoDrawList` | 替换为轻量的纯数据结构 `StudioGizmoDrawList`（仅含基础向量与绘制指令 POD），彻底解除插件系统对引擎的依赖 |
| [StudioWorkbenchSession.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/bindings/StudioWorkbenchSession.hpp#L269-L290) | 直接持有 `LightRhiTarget`（×4）、`WorldRenderer`、`AudioEngine`、`SceneDocument` | 替换为可选注入的 `std::unique_ptr<IViewportSurfaceBridge>`、`ISchemaDocumentHost` 与 `IAssetPreviewProvider` 注册表 |
| [SessionViewport.cpp](file:///c:/Projects/AeroStudio/src/editor/bindings/SessionViewport.cpp) | 约 2800 行内置 3D 相机、Gizmo 拾取、软光栅/GL 纹理发布逻辑 | 拆分为薄层 **Viewport Host 转发器**（将指针/键盘/尺寸事件转发给 `IViewportSurfaceBridge`，并将返回的 `NativeTextureHandle` 注册到 `appHost_`）；3D 相机与 Gizmo 渲染迁入 `AeroEngine` 插件 |
| [PieSessionController.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/pie/PieSessionController.hpp) | 进程内直接实例化 `aero_engine::EngineWorld` 执行物理与帧循环 | 替换为 `IRuntimeSessionBridge`：支持启动外部 Runtime 子进程（或连接已运行的宿主进程），通过 IPC 发送 `Play/Pause/Step/HotReload` 并自动挂载 TCP DAP 调试器 |
| [SessionOutlinerInspector.cpp](file:///c:/Projects/AeroStudio/src/editor/bindings/SessionOutlinerInspector.cpp) | 硬编码遍历 `SceneDocument` 的 `Mesh/Light/Rigidbody/Collider` 组件生成卡片 | 升级为 **Schema 驱动反射面板**：根据外部注册的 `PropertySchema` JSON/描述符动态生成属性卡片，同时原生服务于 XAML 设计时 `DataContext`（ViewModel 样本数据编辑） |
| [MaterialEditorController.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/editors/MaterialEditorController.hpp) & [TilemapAndSpriteTool.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/editors/TilemapAndSpriteTool.hpp) | 强绑定 `LightRhiTarget` 材质球渲染与引擎 `TilemapComponent` | 迁入独立的 `AeroEngine` 编辑器扩展包，通过 `EditorPaneRegistration` 与 `IAssetPreviewProvider` 动态挂载 |
| [ProjectAotPackager.cpp](file:///c:/Projects/AeroStudio/src/editor/publish/ProjectAotPackager.cpp#L465-L492) | 生成硬编码链接 `AeroStudio::Engine` 的 `main_ship.cpp` | 拆分为两层：核心层内置 **UI + RealScript AOT SDK 导出器**（产出 `.aeropak` + C++17 AOT 静态库/头文件供任意宿主集成）；完整独立游戏可执行程序打包由引擎侧 Exporter 模板提供 |

---

## 4. 核心解耦契约（SPI）详细设计

### 4.1 硬件零拷贝视口桥接契约（`IViewportSurfaceBridge`）

`AeroGUI2` 的 [RenderDevice.hpp](file:///c:/Projects/AeroGUI2/include/aero/render/RenderDevice.hpp#L109-L124) 与 [D3D11RenderDevice.hpp](file:///c:/Projects/AeroGUI2/include/aero/render/rhi/D3D11RenderDevice.hpp#L67) 已经原生具备 `NativeTextureHandle` 与 `WrapExternalTexture`。在此之上定义引擎无关视口契约：

```cpp
namespace aero_studio::bridge {

struct ViewportResizeDesc {
    std::uint32_t logicalWidth = 0;
    std::uint32_t logicalHeight = 0;
    std::uint32_t physicalWidth = 0;
    std::uint32_t physicalHeight = 0;
    float dpiScale = 1.0f;
    aero::BackendKind hostUiBackend = aero::BackendKind::D3D11;
    void* hostNativeDevice = nullptr; // 例如同进程插件模式下传入 ID3D11Device*
};

struct ViewportInputEvent {
    enum class Kind : std::uint8_t { PointerDown, PointerMove, PointerUp, Wheel, KeyDown, KeyUp, FocusLost };
    Kind kind = Kind::PointerMove;
    float normX = 0.0f;
    float normY = 0.0f;
    float wheelDelta = 0.0f;
    int button = 0;
    std::uint32_t modifiers = 0;
    std::uint16_t keyCode = 0;
};

struct ViewportFrameOutput {
    std::uint64_t frameRevision = 0;        // 版本未变时 AeroStudio 零开销跳过重绑
    aero::NativeTextureHandle gpuTexture{}; // D3D11 SRV / DXGI Shared Texture / Vulkan / Metal
    std::vector<std::uint8_t> cpuFallback;  // 仅无头测试或跨设备回退时使用
    std::string overlayBadgeText;           // 视口左上角状态徽章文本
};

class IViewportSurfaceBridge {
public:
    virtual ~IViewportSurfaceBridge() = default;
    virtual std::string_view ChannelUri() const noexcept = 0; // 如 "viewport://scene_main"
    virtual void OnViewportVisibilityChanged(bool visible) = 0;
    virtual void OnViewportResized(const ViewportResizeDesc& desc) = 0;
    virtual void OnViewportInput(const ViewportInputEvent& ev) = 0;
    virtual bool PollFrameOutput(ViewportFrameOutput& outFrame) = 0;
};

} // namespace aero_studio::bridge
```

#### 跨进程零拷贝纹理共享时序（Windows DXGI Shared Handle）

```mermaid
sequenceDiagram
    participant UI as AeroStudio (D3D11RenderDevice)
    participant Bridge as RuntimeBridge (Named Pipe / IPC)
    participant Eng as External Engine Process (D3D11 / D3D12)

    UI->>Bridge: OnViewportResized(1600x960, D3D11)
    Bridge->>Eng: IPC ResizeViewport(1600, 960)
    Eng->>Eng: 创建 D3D11_RESOURCE_MISC_SHARED_NTHANDLE 离屏纹理 (Slot 0/1 双缓冲)
    Eng->>Bridge: 返回 Shared NT Handle (DuplicateHandle)
    Bridge->>UI: OpenSharedResource1 -> ID3D11Texture2D* -> NativeTextureHandle
    UI->>UI: WrapExternalTexture() 零拷贝绑定至 <Image Source="viewport://scene_main"/>

    loop 仅在场景变化或 PIE 运行时按需推送
        Eng->>Eng: 渲染 3D 帧至后台共享纹理 Slot
        Eng->>Bridge: IPC FrameReady(slotIndex, frameRevision)
        Bridge->>UI: RegisterExternalViewportTexture() 标记脏区域并唤醒消息循环
        UI->>UI: D3D11 硬件直接采样合成 IDE + HUD + 视口画面（0 字节 CPU 拷贝）
    end
```

> [!TIP]
> 在纯 UI 研发项目（未连接外部游戏引擎）中，XAML 设计器的 `3D Backdrop` 按钮自动升级为 **Stage Backdrop（参考背景层）**：支持加载任意游戏实机截图（`.png/.jpg`）、设计稿描图垫底（可调不透明度）或暗色网格画布，无需启动任何 3D 引擎即可完成高保真 HUD 还原。

---

### 4.2 Schema 驱动的对象树与属性反射契约（`ISchemaInspector`）

将当前硬编码的 `SceneDocument` Outliner 与 Entity Inspector 抽象为通用的 **Schema 驱动模型**，使其同时服务于：
1. **XAML 设计时 ViewModel 样本数据（Sample Data / DataContext）编排**；
2. **自定义 JSON / `.casset` 业务配置表可视化编辑**；
3. **外部引擎（如 `AeroEngine`）通过 IPC 同步过来的场景节点树（Scene Outliner）**。

```mermaid
classDiagram
    class ISchemaDocumentHost {
        +GetDocumentKind() string_view
        +EnumerateTreeNodes(outNodes) void
        +GetNodePropertySchema(nodeId, outCards) bool
        +ApplyPropertyMutation(nodeId, cardId, propPath, value, mergeKey) bool
        +ExecuteCardAction(nodeId, cardId, actionId) bool
    }
    class PropertyCardSchema {
        +string cardId
        +string title
        +string iconKey
        +bool removable
        +vector~PropertyFieldSchema~ fields
    }
    class PropertyFieldSchema {
        +string path
        +string label
        +FieldKind kind
        +string currentValue
        +double minVal
        +double maxVal
        +vector~string~ enumOptions
        +string assetFilterExt
    }
    ISchemaDocumentHost --> PropertyCardSchema
    PropertyCardSchema --> PropertyFieldSchema
```

所有经由 `ApplyPropertyMutation` 发起的修改，统一封装为可逆的 `EditorTransactionBus` 命令（保留 Coalesce 连续拖拽合并与完整 Undo/Redo 历史）。

---

### 4.3 外部运行时生命周期、热重载与调试契约（`IRuntimeSessionBridge`）

剥离进程内 `PieSessionController` 后，`AeroStudio` 顶栏的 **Play / Pause / Step / Stop / Hot-Reload** 按钮保持交互不变，底层改为驱动 `IRuntimeSessionBridge`：

1. **启动与连接模式（Run Configurations）**
   - **Standalone UI Runner（内置轻量模式）**：直接在独立沙箱窗口中运行当前项目的 `AeroGUI2` XAML + `RealScript` VM，用于毫秒级预览 UI 交互、按钮路由、数据绑定与 Storyboard 动画，无需任何外部引擎。
   - **Launch External Host（外部引擎启动模式）**：根据 `.aeroproj` 中的 `"runtimeExecutable"` 与 `"runtimeArgs"` 拉起外部游戏程序，传入 `--aero-ipc <pipe>` 与 `--dap-port <port>`。
   - **Attach to Process（附加模式）**：直接连接到正在运行的开发版游戏客户端。
2. **双通道实时热重载**
   - **XAML 毫秒级热更新**：保存或实时编辑 `.xaml` 时，通过 IPC 发送 `HotReloadXaml { assetGuid, relPath, xamlText }`，宿主中的 `AeroGUI2` 直接热替换视觉树，保持游戏状态不中断。
   - **RealScript 热重载与断点调试**：编译产出 `.rslo` 字节码模块推送给宿主热替换，并复用现有的 `ScriptDebuggerSession`（TCP DAP）实现源码断点、单步执行、调用栈与变量监视。

---

## 5. 纯硬件渲染与桌面性能架构

剥离 `aero_engine` 后，`AeroStudio` 的渲染与事件循环模型将变得极其干净高效：

1. **默认硬件后端策略（[SessionInternal.hpp](file:///c:/Projects/AeroStudio/src/editor/bindings/SessionInternal.hpp)）**
   - Windows 桌面默认：`RequestedBackend::Auto` -> **`D3D11`**（支持 `--ui-backend d3d12 | vk | gl | sw` 显式覆盖）；
   - macOS 桌面默认：`Metal`；
   - Linux 桌面默认：`Vulkan` -> `OpenGL`；
   - Headless CI / 单元测试：`--headless-smoke` 保持 `Software` 确定性离屏光栅，确保无 GPU 的云服务器 CI 100% 稳定运行。
2. **事件驱动 0% 空载 CPU 模型（[SessionLifecycle.cpp](file:///c:/Projects/AeroStudio/src/editor/bindings/SessionLifecycle.cpp)）**
   - 无后台 3D 视口轮询后，只要没有正在播放的 `UI Storyboard` 且外部 `IViewportSurfaceBridge` 未推送新帧，主线程直接驻留在操作系统 `MsgWaitForMultipleObjects` 原生阻塞等待中，空载 CPU 稳定为 **`0.0%`**。
   - 窗口缩放、分栏拖拽、XAML 画布缩放平移与代码滚动全程运行在 D3D11 硬件顶点环形缓冲与字形图集上，在 4K / 200% DPI 屏幕下稳定满帧运行。

---

## 6. 渐进式四阶段落地方案（平滑迁移、不破坏现有测试）

为了避免“推倒重来”式的断崖重构，建议分 4 个阶段平滑推进，每个阶段均可独立编译并通过测试验证：

```mermaid
flowchart LR
    P1["阶段一：清理头文件污染<br/>& 纯硬件 UI 默认配置"] --> P2["阶段二：引入 bridge/ 契约层<br/>封装 LegacyEngineAdapter"]
    P2 --> P3["阶段三：CMake 解耦开关<br/>AEROSTUDIO_EMBED_ENGINE=OFF"]
    P3 --> P4["阶段四：物理拆仓<br/>独立 AeroEngine + 跨进程共享纹理"]
```

### 阶段一：解除插件与核心层头文件耦合 + 固化硬件渲染默认项
1. 移除 [EditorPluginRegistry.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/plugins/EditorPluginRegistry.hpp#L3) 对 `WorldRenderer.hpp` 的包含，使插件系统、命令总线、事务总线、XAML 控制器与代码桥接器完全零引擎头文件依赖。
2. 在工作台设置（`.aerocache/preferences.json`）与状态栏中展示当前 `AeroGUI2` 硬件设备信息（如 `GPU: D3D11 Hardware`）。

### 阶段二：建立 `include/aero_studio/bridge/` SPI 契约并收拢现有引擎调用
1. 新增 `IViewportSurfaceBridge`、`ISchemaDocumentHost`、`IRuntimeSessionBridge`、`IAssetPreviewProvider` 四个纯虚接口。
2. 将原本散落在 `SessionViewport.cpp`、`SessionOutlinerInspector.cpp`、`PieSessionController.cpp` 中的 `aero_engine` 直接调用收拢进单一适配器类 `EmbeddedAeroEngineBridge` 中。
3. 增加内置的 **`StandaloneUiPreviewRunner`**（纯 `AeroGUI2` + `RealScript` UI 运行时预览器），使纯 UI 项目点击 `Play` 即可直接交互测试 XAML 界面与脚本。

### 阶段三：CMake 编译期解耦（默认纯编辑器构建）
1. 在 `CMakeLists.txt` 中引入选项 `option(AEROSTUDIO_BUILD_LEGACY_ENGINE "Build embedded aero_engine adapter" OFF)`。
2. 当设为 `OFF`（新默认值）时，`aero_studio` 完全不编译 `src/engine/*`，默认工作流自动以 **XAML Split Designer + Code (.rs) + Visual Graph + UI Storyboard** 为核心工作台布局，编译体积与构建耗时预计降低 **45% ~ 55%**。

### 阶段四：物理拆仓与跨进程 DXGI 共享纹理宿主
1. 将 `include/aero_engine/`、`src/engine/` 及材质/Tilemap 扩展迁入独立的 `AeroEngine` 仓库。
2. 在 `AeroEngine` 仓提供 `aero_runtime_host.exe`（实现 Named Pipe JSON-RPC + DXGI `NTHANDLE` 共享纹理输出），在 `AeroStudio` 中打开含引擎配置的 `.aeroproj` 时自动拉起并嵌入视口，完成工业级“工作台与引擎彻底分立”的最终闭环。

---

## 7. 2D/3D 场景所见即所得（WYSIWYG）编辑与多级 Inspector 接入规范

当后续为解耦后的 `AeroStudio` 挂载任意外部 2D/3D 场景引擎时，采用以下五层协同规范实现与原生内置引擎完全一致的 60~144Hz 所见即所得体验：

### 7.1 双端权限切分：主控文档真值 vs. 从属视觉镜像

```mermaid
flowchart LR
    subgraph ED["AeroStudio（主控端：真值与事务）"]
        DOM["Scene Graph DOM<br/>+ Prefab Overrides"]
        UNDO["EditorTransactionBus<br/>Undo / Redo / Coalesce"]
        OVL["AeroGUI2 矢量叠加层<br/>2D/3D Gizmo & 吸附标尺"]
        INSP["三层渐进式 Inspector<br/>Schema + XAML 插件 + 副视口"]
    end

    subgraph ENG["2D/3D Engine Host（从属沙箱端：渲染与空间求交）"]
        WORLD["Live Slave World<br/>增量属性补丁应用"]
        PICK["GPU R32G32_UINT / BVH<br/>点选与框选射线拾取"]
        TEX["DXGI Shared Texture<br/>主视口 + 256x256 预览通道"]
    end

    DOM -->|"共享内存指令环 (<0.05ms)<br/>Spawn / Patch / PreviewTRS"| WORLD
    OVL -->|"流式拖拽变换 & 拾取请求"| PICK
    WORLD --> TEX
    TEX -->|"零拷贝 SRV + 帧头元数据<br/>(CameraVP + 选中物体 Bounds)"| OVL
    PICK -->|"命中 EntityIds / 射线交点"| DOM
    DOM <--> UNDO
    DOM <--> INSP
```

- **编辑器持有唯一编辑态真值**：大纲节点树（Outliner）、多选集合、Prefab 覆写差异以及撤销重做栈全部驻留在 `AeroStudio` 进程内，UI 交互零等待。
- **引擎进程作为无状态从属镜像（Live Slave World）**：通过本地共享内存环形队列（Shared-Memory RingBuffer）或 Named Pipe 接收增量补丁；即使引擎进程重启，`AeroStudio` 也可在百毫秒内重放当前场景快照恢复现场。

---

### 7.2 混合双层视口操纵（Hybrid Viewport Overlay Gizmo）

为了兼顾 **高 DPI 矢量锐度**、**零往返拖拽延迟** 与 **真实 3D/2D 遮挡关系**，视口操纵分为两层协同绘制：

1. **引擎侧帧头元数据同步（`ViewportFrameMetadata`，固定 192 字节 POD）**
   - 引擎每次发布新帧时，同步附带当前相机的 `viewMatrix`、`projMatrix`、`cameraWorldPos`、正交/透视标志，以及当前选中对象集合的合成世界枢轴 `pivotWorldTRS` 与世界包围盒 `worldAABB`。
2. **编辑器原生高 DPI 矢量操纵层（`AeroGUI2` 硬件绘制）**
   - **3D 场景模式**：在 `<ViewportSurface>` 顶层直接用 `AeroGUI2` 绘制抗锯齿三轴平移/旋转/缩放 Gizmo、右上角视角魔方（Orientation Cube）及变换数值浮窗；鼠标拖拽时在 `AeroStudio` 本地利用 `viewProj` 射线与轴/平面求交立即算出高精度 `deltaTRS`，一边流式下发 `PreviewTransform` 让引擎画面实时跟随，松手时合并为单条 `EditorTransactionBus` 记录。
   - **2D 场景模式**：顶层自动切换为 **8 控制柄 `RectTransform` 包围框、Sprite `Pivot` 圆心拖拽点、2D 多边形碰撞体顶点编辑手柄、像素网格标尺与 Tilemap 笔刷预览框**（与 XAML 设计器共享同一套高帧率操纵手感）。
   - **像素级点选与拉框多选**：点击或框选松手时，向引擎发起 `PickEntitiesInRect(x0, y0, x1, y1)`（读取引擎 GPU `R32G32_UINT` 拾取纹理或 BVH），返回命中 `entityIds` 并同步刷新 Outliner 与 Inspector。
   - **深度遮挡辅助图元**：需要与 3D 场景发生真实深度遮挡的图元（如骨骼蒙皮连线、光照衰减锥、物理碰撞网格、NavMesh），由引擎直接在共享离屏纹理内绘制。

---

### 7.3 三层渐进式 Inspector 架构（覆盖全部简单与复杂对象）

剥离引擎后，`AeroStudio` 无需硬编码任何具体游戏组件，通过三层机制满足所有类型的 Inspector 需求：

| 层级 | 覆盖比例 | 适用场景 | 实现机制 |
| :--- | :--- | :--- | :--- |
| **Tier 1：声明式 Schema 自动面板** | ~80% | 常规 2D/3D 组件（`Transform`、光源、刚体、相机、脚本导出字段、基础配置资产） | 引擎握手时注册 `ComponentSchemaRegistry` JSON（含字段类型、分组、滑条区间、单位、`visibleWhen` 条件显隐、`[AssetRef]` / `[EntityRef]` 过滤）；`AeroStudio` 自动拼装标准折叠卡片，原生支持**多选批量编辑（Mixed `—`）**、**Prefab 蓝色覆写竖条**、**搜索过滤**与**组件复制粘贴**。 |
| **Tier 2：XAML + RealScript 定制面板** | ~15% | 复杂业务交互组件（2D 九宫格切图器、地形笔刷、粒子曲线编辑器、AI 黑板、碰撞体拟合工具） | 引擎扩展包直接附带 `editors/*.xaml` + `*.rs` 插件（基于 `[CustomEditor("TargetType")]` 与 `[PropertyDrawer]`）；选中对象时硬件挂载 `.xaml` 至右侧卡片区，属性修改自动进 Undo 栈，自定义功能按钮通过 `InvokeEngineCommand` 调用引擎原生算法（如自动生成凸包、烘焙光照）。 |
| **Tier 3：内嵌副视口预览通道** | ~5% | PBR 材质球实时旋转预览、3D 模型/骨骼动作预览窗、2D 图集切片与锚点预览 | 复用 `IViewportSurfaceBridge` 多通道能力，在 Inspector 底部嵌入 `<Image Source="viewport://inspector_preview"/>`（共享 `256×256` 离屏 GPU 纹理），支持鼠标拖拽旋转预览球或缩放平移 2D 切片。 |

> [!NOTE]
> 由于 `AeroStudio` 自身就是自举的 **XAML + RealScript** 宿主（见 [EditorPluginRegistry.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/plugins/EditorPluginRegistry.hpp#L63-L119)），Tier 2 自定义 Inspector 完全无需重新编译任何 C++ 编辑器代码——外部引擎团队只需编写 `.xaml` 界面与 `.rs` 脚本即可热加载任意复杂的专属工具面板。

#### `ComponentSchema` 注册协议示例

```json
{
  "typeId": "Engine3D.SpotLight",
  "displayName": "Spot Light",
  "category": "Lighting",
  "icon": "light_spot",
  "actions": [
    { "id": "MatchSceneView", "label": "Align With Viewport Camera" }
  ],
  "fields": [
    { "path": "color", "label": "Color", "kind": "ColorHDR", "default": "#FFF8EBFF" },
    { "path": "intensity", "label": "Intensity", "kind": "Float", "min": 0.0, "max": 50.0, "step": 0.1, "unit": "lm" },
    { "path": "innerConeDeg", "label": "Inner Angle", "kind": "Float", "min": 1.0, "max": 89.0, "unit": "deg" },
    { "path": "outerConeDeg", "label": "Outer Angle", "kind": "Float", "min": 1.0, "max": 89.5, "unit": "deg" },
    { "path": "cookieTex", "label": "Cookie", "kind": "AssetRef", "filterExt": ".png,.dds,.ktx2" }
  ]
}
```

---

### 7.4 资产拖入视口“实时虚影预览”（WYSIWYG Drag & Drop）

从 `Content Drawer` 将 `.gltf` 模型、`.png` 精灵、`.aprefab` 预制体或 `.amat` 材质拖入 2D/3D 视口时遵循三阶段事务协议：

1. **`BeginAssetDrag(assetGuid, assetPath, ext)`**：鼠标进入视口时通知引擎宿主预加载预览资源。
2. **`UpdateAssetDrag(normX, normY, snapEnabled, gridStep)`**：鼠标移动过程中，引擎实时计算相机射线与 3D 地面/网格表面（或 2D 平面）交点，在场景中渲染**半透明跟随预览虚影（Ghost Entity）**；若拖入的是材质资产，则实时对光标命中的网格子集进行非破坏性材质预览替换。
3. **`CommitAssetDrop()` / `CancelAssetDrag()`**：
   - 若移出视口或按 `Esc`，引擎立即销毁预览虚影，文档零污染；
   - 若松开左键确认放置，引擎返回最终落点 `TRS` 与实例化节点快照，`AeroStudio` 将新节点正式写入 `Scene Graph DOM`、自动切换选中态展开右侧 Inspector，并记录一条可一键撤销的事务。

---

## 8. 待确认的关键架构决策

在后续正式启动代码剥离前，有以下 3 个边界决策可供您拍板：

1. **纯 `AeroStudio` 的默认核心面板布局**：剥离 3D 引擎后，未挂载外部引擎插件时，是否默认隐藏 `Scene Viewport / Outliner / Tilemap` 面板，直接以 **`Objects & Timeline + XAML Split Designer + Code (.rs) + Inspector + UI Storyboard`** 作为启动默认工作区？
2. **内置“纯 UI 交互运行模式（UI Play Mode）”**：点击顶栏 `▶ Play` 时，在未配置外部游戏引擎的项目中，是否内置一个轻量的 **XAML + RealScript 实时交互预览模式**（让按钮点击、数据绑定、Storyboard 动画和断点调试直接在 `Game / App Preview` 面板中跑起来）？
3. **剥离形式优先级**：下一步倾向于先在当前仓库内通过 **CMake 开关 + `bridge/` 接口完成逻辑剥离**（保留可选挂载能力），还是直接将 `src/engine` 物理移除出本仓库？
