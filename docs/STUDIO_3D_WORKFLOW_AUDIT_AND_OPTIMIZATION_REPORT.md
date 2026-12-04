# AeroStudio 3D 游戏全流程研发审计与工程优化报告
**—— 基于旗舰级 3D 科幻战术动作冒险样板《Sentinel Outpost: Starfall Spire》的五角色实战验收**

- **审计对象**：`AeroStudio`（自举解耦工作台 Layer 1–4 + `Aero.UI.Workbench` Shell）与 `AeroEngine`（零 RTTI `/GR-` 3D 运行时、D3D11/SW PBR 渲染器、Jolt/Deterministic 双后端 3D 物理、3D NavMesh 寻路与独立播放器）双仓协同体系
- **样板工程**：`examples/3d_sentinel_outpost`（《哨兵前哨：星陨尖塔》，共 71 个工程文件 / 47 个核心创作资产、27 个 v2 主关卡实体、蒙皮骨骼 glTF 2.0 角色与武器挂点、4 通道 PBR 贴图与自定义菲涅尔护盾 ShaderGraph、3D 空间音频、AI 状态图、5 套 RealScript 3D 玩法脚本、3D 世界空间全息终端与战术 HUD）
- **本地化范围**：覆盖英文（`en`）、简体中文（`zh`）、日文（`jp`）与阿拉伯语 RTL（`ar`）全四语种 **716 个唯一词条零差异对齐（0-diff parity）** 与 `1440×860` 五槽位零重叠布局验收
- **质量门禁状态**：**AeroEngine CTest 3/3 (100%, 6.04s)** · **AeroStudio CTest 8/8 (100%, 281.09s)** · **Unified Workbench E2E 224 项 Schema 校验通过 + INFRA-01..02 (2/2) + S2D-01..05 回归 (5/5) + S3D-01..05 五角色全链路 E2E (5/5) 全部通过** · **独立导出 `SentinelOutpost.exe --frames 45` 0 报错通过**

---

## 一、 执行摘要（Executive Summary）

继 2D 横版动作样板工程《Cyber Knight: Neon Ruins》全链路打通之后，本次专项工程进一步对标成熟商业 3D 游戏工作室的完整 5 角色研发编制（**3D 关卡与灯光导航策划、3D 技术美术与绑定着色音频师、3D 物理/角色控制/NavAI 程序员、3D 世界空间与 HUD UI 及四语本地化设计师、QA 实机测试与独立包发布工程师**），在 `AeroStudio` 中完整构建并实机跑通三区域 3D 科幻战术动作冒险垂直切片 **`examples/3d_sentinel_outpost`**，同时对 3D 工作流全面板、双仓组件 Schema 契约、glTF 3D 检视与预览管线、Jolt 3D 物理与鼠标视角输入、四语种本地化一致性及 `.aeropak` 3D 资产独立打包进行了穿透式审计与闭环升级。

本次联合攻坚共识别并根治 **24 项 3D 关键工程断路与体验短板**，取得五大核心突破：
1. **双仓 3D 组件 Schema 与 `.ascene` v2 完备对齐，新增 3D 广告牌粒子与弹簧臂相机**：在 `AeroEngine`（`/GR-` 零 RTTI）与 `AeroStudio` 离线 Schema 中 1:1 补齐 `Collider3D`（`Box/Sphere/Capsule` 三形态碰撞与线框 Gizmo）、`RigidBody3D`（阻尼/弹性/摩擦）、`WorldEnvironment`（天空/地平线/地面/体积雾色与 HDR Bloom/SSAO/FXAA）、`PointLight3D/CastShadows`、`AudioSource`（`Spatial3D` + `MaxDistance`）、`UiDocumentMount/DepthOcclude`、`NavAgent3D/AutoRepath`；为 `CameraComponent` 新增 3D 弹簧臂（`FollowTargetId`、`ArmLength`、`SocketOffset`、`SpringCollision` 射线防穿墙拉近）；全新实现 11 参数深度测试 3D 广告牌粒子组件 **`ParticleEmitter3D`**。
2. **打通编辑期 3D NavMesh 烘焙可视化、表面吸附与多类型资产 3D 视口直拖**：在 `aero_runtime_host` 与工作台之间建立编辑态 `bake_navmesh_3d` 与 `toggle_navmesh_gizmos` 双向 RPC 与可行走网格线框叠加；实现支持预制体与撤销栈的 `snap_selected_to_surface` 表面贴合及 `align_camera_with_view` 视角对齐相机；打通 `.glb`/`.gltf`（自动挂载 `Animator3D`）、`.xaml`（自动配置 `WorldSpace=true, DepthOcclude=true`）、`.wav`（`Spatial3D=true`）与 `.aseq` 向 3D 视口射线落点的直接拖放实例化。
3. **重塑专业级 glTF 3D 蒙皮资产检视器与 `.amat` 双仓材质规范**：实现支持二进制 `.glb` 与外部/Base64 `.gltf` 的 `GltfPreviewDocument` 解析器与带深度缓冲光照、青色线框及骨骼挂点高亮的 3D 旋转/动画预览视口（`viewport://asset_preview`），完整展示顶点/三角面/包围盒、`Hand_R` 等骨骼挂点、多动画片段点击切换播放、`.glb.import` 缩放系数持久化（双仓加载器同步消费 `scale=`）及一键 `Instantiate in Scene`；统一 `.amat` 材质标志位为引擎原生 `double_sided` / `alpha_blend` 规范并保持旧版驼峰键读取兼容。
4. **贯通 Jolt 3D 物理切换、3D 鼠标视角输入与单一真源 3D RealScript SDK**：在 `ProjectSettings` 中落地 `[Deterministic | Jolt]` 3D 物理后端交互切换与 `mouseButtons` 输入绑定；在 `EngineWorld`、`PlayerMain`、`aero_runtime_host`（`feed_mouse`）与 `EngineScriptSdkManifest.hpp` 四端 1:1 补齐 9 项 3D 脚本 API（鼠标增量、球体范围检测、3D 射线测距、`LookAt3D`、动态灯光强度/颜色、3D 粒子开关）与 `Aero.Behavior` 便捷封装，并升级 `TemplateKind::Action3D` 为开箱即玩的完整 v2 3D 工程模板。
5. **达成 `en/zh/jp/ar` 四语种 716 键零差异对齐与 3D 独立包完整交付**：全量补齐 53 个新增 3D UI 词条，经自动化 XML 审计确认英、中、日、阿（RTL）四套词典 **716 键精确 0 差异对齐**，五槽位在 `1440×860` 下零越界零重叠；`ProjectAotPackager` 自动追踪并封装 `.glb`/`.gltf` 及全部 `.import`/`.bin` 侧车文件，导出的 `SentinelOutpost.exe` 独立运行 45 帧零报错退出。

---

## 二、 五大工作室角色研发 `3d_sentinel_outpost` 全流程体验纪实

### 2.1 角色一：3D 关卡与灯光导航策划（3D Level, Lighting & Navigation Designer）
- **核心任务**：搭建三区域连续可行走科幻前哨主场景 `scenes/SentinelOutpost.ascene`（共 27 个主实体：Zone A 停机坪、全息安检门与世界空间终端 `HoloTerminal`；Zone B 重力导管、动态刚体箱 `GravityCoreCrate`、压力板触发器与能量桥 `EnergyBridge`；Zone C 核心尖塔竞技场、掩体立柱 `OutpostPillar`、巡逻哨兵与终点 `StarfallCore`），调校 `OutpostEnvironment` 天空雾效后处理与多光源阴影，烘焙 3D 导航网格并执行表面贴合与视口拖放布景。
- **修复前痛点**：
  1. `WorldEnvironment` 离线 Schema 与 `.ascene` 缺少 `FogColor` 及完整天空/地平线/地面色彩对齐；`PointLight3D` 未暴露 `CastShadows`；`CameraComponent` 缺少 3D 第三人称弹簧臂与防穿墙属性。
  2. 编辑模式下无法直接烘焙并预览 3D `NavMesh` 可行走网格线框，视口菜单也缺少 `Bake 3D NavMesh`、`NavMesh Wireframe` 与 `Align Selected Camera to View`（且相机投影切换菜单存在英文硬编码）。
  3. Outliner 新建菜单缺少点光源、聚光灯、世界环境、3D 角色、3D 导航代理、3D 粒子与 3D 世界空间 UI 快捷创建入口。
  4. 将 `.xaml`、`.wav`、`.aseq` 拖入 3D 视口会被 `EditorDragDropService` 拒绝；拖入带骨骼动画的 `.glb` 不会自动挂载 `Animator3D`。
- **修复后体验与 `S3D-01` 实测结果**：
  - 修改 `OutpostEnvironment`（`Exposure=1.35`、`FogDensity=0.018`、`FogColor=#1E293B`、`BloomIntensity=0.55`）、`StarSunLight`（`Intensity=2.65`）并一键创建开启阴影的 `PointLight3D`，属性实时同步至 `aero_runtime_host` 并无损写回 `.ascene`。
  - 执行 `bake_navmesh_3d` 立即完成编辑态与运行态 3D 导航网格烘焙，`_vpNavMeshGizmosOn` 自动置为 `true` 并回报有效可行走网格单元数（`walkableCells > 0`），`toggle_navmesh_gizmos` 双向切换视口导航线框显隐。
  - 将 `GravityCoreCrate` 抬高至 `Y=6.5` 后执行 `snap_selected_to_surface`，精准贴合至下方甲板表面，且单步 `Undo` / `Redo` 坐标恢复误差 `< 1e-3`；切换右视图后对 `MainSpringCam3D` 执行 `align_camera_with_view` 即刻同步视口位姿。
  - 从资源面板将 `meshes/OutpostPillar.glb` 与 `ui/HoloTerminal.xaml` 直接拖入 3D 视口，分别精准在三维落点生成 `MeshRenderer3D`（`ExternalGltf`）实体与默认开启 `WorldSpace=true, DepthOcclude=true` 的 `UiDocumentMount` 实体。

### 2.2 角色二：3D 技术美术与绑定着色音频师（3D Technical Artist: Rigging, PBR/Shader & Spatial Audio）
- **核心任务**：通过确定性纯 Python 管线 `tools/generate_3d_assets.py` 生成主角蒙皮网格 `VanguardHero.glb`（1,176 顶点 / 540 三角面，11 骨骼含右手武器挂点 `Hand_R`，5 段关键帧动画 `Idle`/`Run`/`Jump`/`Slash`/`Shoot`）、敌方机甲 `SentinelBot.glb`（912 顶点 / 384 三角面，5 骨骼，3 段动画 `Patrol`/`Chase`/`Stunned`）、5 件模块化静态 `.glb`（含 `PulseBlade.glb` 能量剑与 `StarfallCore.glb`）、10 张 256×256 四通道 PBR 贴图（切线空间法线/金属粗糙度/自发光）、5 个 `.amat` 材质、12 节点菲涅尔护盾着色器图 `graphs/PulseShield.agraph` 以及 6 段 16-bit 动态包络空间音效 `.wav`。
- **修复前痛点**：
  1. glTF 检视器仅显示静态简略统计，无法解析骨骼关节/挂点列表（`jointNames`）与动画片段名（`animNames`），不支持在检视器内选择片段播放 3D 骨骼动画预览，无法读写 `.glb.import` 的 `scale` 缩放侧车，也缺少一键实例化至当前场景的快捷按钮。
  2. `AeroEngine` 的 `GltfLoader` 未消费 `.glb.import` / `.gltf.import` 中的 `scale=<float>` 参数。
  3. 工作台材质检视器保存双面/透明开关时写出驼峰键名 `doubleSided` / `alphaBlend`，而引擎侧 `MaterialAsset::ParseFromText` 仅识别下划线键名 `double_sided` / `alpha_blend`，存在双仓材质标志位失步隐患。
  4. `AudioSource` 缺少 `Spatial3D` 与 `MaxDistance` 衰减半径暴露。
- **修复后体验与 `S3D-02` 实测结果**：
  - 检视 `meshes/VanguardHero.glb` 时，`HostGetInspectedAssetKind() == "MeshGltf"`，准确呈现 `1176` 顶点、`540` 三角面、骨骼挂点 `Hand_R` 以及全部 5 段动画片段按钮；点击切换 `Run` / `Slash` 并开启播放，检视器 3D 预览窗实时渲染带骨骼挂点高亮的动画姿态。
  - 修改缩放为 `scale=1.25` 保存 `.import` 后重选资产，磁盘侧车与检视器数值精准往返，引擎 `GltfLoader` 同步缩放顶点、包围盒、骨骼逆绑定矩阵与位移动画轨；点击 `Instantiate in Scene` 自动生成挂载 `MeshRenderer3D` 与 `Animator3D` 的场景实例。
  - 编译 `PulseShield.agraph` 成功产出 GLSL 着色器代码（`last_compiled_graph_is_glsl == true`）；修改 `VanguardArmor.amat` 为 `metallic=0.82, roughness=0.22, double_sided=true` 后切至 `StarfallCoreShield.amat` 再切回，UI 滑杆与开关 100% 保持不重置，且磁盘写出引擎原生兼容的 `double_sided=true`。
  - `PulseShot.wav` 呈现真实 64 段动态 PCM 波形峰值并支持拖拽试听；`VanguardHero` 上的 `AudioSource/Spatial3D=true` 与 `MaxDistance=42.5` 完整持久化落盘。

### 2.3 角色三：3D 玩法、物理与 AI 程序员（3D Gameplay, Physics & NavAI Programmer）
- **核心任务**：在 `ProjectSettings` 中启用 `Jolt` 3D 物理引擎与键鼠复合动作映射（`Shoot` 绑定 `J` + 鼠标左键，`Slash` 绑定 `K` + 鼠标右键），构建哨兵状态图 `graphs/SentinelAI.agraph`（`Patrol` / `Chase` / `Stunned`），编写 `VanguardController.rs`、`SentinelController.rs`、`GravityPuzzleController.rs`、`StarfallCorePickup.rs`、`HoloTerminalController.rs` 五套核心 3D 玩法脚本，并验收 `Action3D` 新建项目模板。
- **修复前痛点**：
  1. `ProjectSettings` 仅支持配置 2D 物理后端，缺少 `physicsBackend3D`（`Deterministic` / `Jolt`）字段与分段选择器，且 `InputMap` 不支持鼠标按键（`Left`/`Right`/`Middle`）与鼠标移动增量（`GetMouseDeltaX/Y`）。
  2. `Collider3D` 仅支持单一盒体，缺少胶囊体（`Capsule`）与球体（`Sphere`）在 `DeterministicPhysics` 与 `JoltBackend3D`（`JPH::CapsuleShape`）中的统一支撑。
  3. 3D 实战脚本所需的球形范围命中（`OverlapSphere3DFirst`）、3D 射线精确测距（`Raycast3DDistance`）、朝向目标（`LookAt3D`）、动态灯光控制（`SetLightIntensity3D`/`SetLightColor3D`）与 3D 粒子启停（`SetParticleEmitting3D`）尚未在双仓注册。
  4. `TemplateKind::Action3D` 新建工程模板内容单薄，缺少可直接运行的 3D 角色控制器、地面碰撞体、环境光与输入绑定。
- **修复后体验与 `S3D-03` 实测结果**：
  - 在 `ProjectSettings` 中于 `Deterministic` 与 `Jolt` 之间自由切换并保存，`project.aeroproj` 中 `"physicsBackend3D": "Jolt"` 与 UI 状态严格同步。
  - `SentinelAI.agraph` 编译生成的 RealScript 状态机完整发射 `OnEnterPatrol`、`OnTickPatrol`、`OnEnterChase`、`OnTickChase`、`OnEnterStunned`、`OnTickStunned` 钩子。
  - `VanguardController.rs` 在工作台内一键 `Save & HotReload` 0 诊断通过；通过标准 JSON-RPC 调用 `aero_studio.exe --lsp-stdio` 一次性打开 `examples/3d_sentinel_outpost/scripts/` 下全部 **5 个 `.rs` 脚本**，全部收到诊断通知且 **错误数为 0**。
  - 全新升级的 `Action3D` 模板自动生成含主相机、太阳光、世界环境、带碰撞竞技场地板与 `PlayerHero3D` 的完整 v2 `Main.ascene` 及 0 编译错误的 `PlayerController3D.rs`，经 C++ 单元测试与 `ProjectValidator` 0 报错验证通过。

### 2.4 角色四：3D 世界空间与 HUD UI 及四语本地化设计师（3D World-Space/HUD UI & i18n Designer）
- **核心任务**：设计挂载于 3D 关卡实体上的交互式全息终端 `ui/HoloTerminal.xaml`（`Locked`/`Unlocked` 视觉状态）与全屏战术叠加层 `ui/OutpostHud.xaml`（准星、护盾条 `ShieldBar`、能量条 `EnergyBar`、任务目标 `ObjectiveText`、威胁告警 `ThreatStatusText`、底部键位提示与 `VictoryBanner`，含 `Normal`/`CombatAlert`/`LowShield`/`Victory` 四状态组及 `OutpostHudPreview.json` 预览数据），并全面审计 `en`/`zh`/`jp`/`ar` 四语种动态切换体验。
- **修复前痛点**：
  1. `UiDocumentMount` 在离线 Schema 与引擎间缺少 `DepthOcclude`（3D 深度遮挡开关）统一暴露；3D 视口拖放不支持直接置入 `.xaml` 世界空间面板。
  2. 新增的 glTF 检视器、3D 视口导航网格菜单、3D 对象创建子菜单与 3D 物理设置需要在 `en`、`zh`、`jp`、`ar` 四套语言词典中保持 100% 同步并在运行时切换语言时即时刷新。
- **修复后体验与 `S3D-04` 实测结果**：
  - 从 `SentinelOutpost.ascene` 选中 `HoloTerminal` 下钻进入 `ui/HoloTerminal.xaml`（面包屑深度 `2`），开启 `Live Backdrop` 即可在真实 3D 停机坪渲染底图之上所见即所得地排布全息终端卡片；一键 `breadcrumb_pop` 返回场景（深度 `1`）后继续下钻至 `HudOverlayMount -> ui/OutpostHud.xaml`（深度 `2`），绑定 `OutpostHudPreview` 设计数据并切换 `Victory` 状态，通关动效横幅即时呈现。
  - 在同一会话中连续执行 `en -> zh -> jp -> ar -> en` 五次实时语言切换：`en`/`zh`/`jp` 保持 `LeftToRight`，阿拉伯语 `ar` 自动切换 Shell 为 `RightToLeft` 同时保持 3D `SceneViewport` 为 `LeftToRight`（防止三维坐标系镜像翻转）；五次切换下 5 大核心停靠槽位在 `1440×860` 窗口内 100% 零越界、零重叠。
  - 自动化脚本解析校验 `ui/Language-{en,zh,jp,ar}.xaml` 四份词典：各自包含 **716 个唯一键，任意两语种对称差集均为 0**。

### 2.5 角色五：QA 实机测试与独立包发布工程师（QA & Standalone Release Engineer）
- **核心任务**：连接真实 `aero_runtime_host.exe` 对 `SentinelOutpost.ascene` 执行 3D PIE 实机联调（注入 `MoveForward`、`MoveRight`、`Jump`、`Shoot`、`Slash` 复合动作，验证 3D 角色移动滑行、跳跃、射击/挥砍判定、HUD 实时刷新与 `Remote` 远程实体树检视），随后导出独立可分发 Windows 3D 游戏包 `SentinelOutpost.exe` + `cooked_assets/game.aeropak` 与 Native C++17 AOT 工程，并验证独立进程实机运行。
- **修复前痛点**：
  1. `AssetDatabase` 与 `ProjectAotPackager` 在扫描和烹饪 3D 工程时，需要完整追踪 `.ascene` / `.amat` 引用的 `.glb`、`.gltf` 网格及其关联 `.glb.import` / `.gltf.import` / `.bin` 侧车文件，否则独立导出包在脱离源码目录运行时会丢失模型或缩放配置。
  2. PIE 模式下游戏视口鼠标移动与按键需要通过 `feed_mouse` 实时转发至外部 `aero_runtime_host` 驱动 3D 视角与射击输入。
  3. `unified_e2e_driver` 需要扩展暴露 `gltf` 扩展骨骼/动画/缩放统计、`HostGetInspectedAssetKind` 与 `physics_backend_3d` 状态查询，且 E2E Schema 校验器需正式纳入 `studio_3d_showcase`（`S3D`）目录规范。
- **修复后体验与 `S3D-05` 实测结果**：
  - 启动 `enable_runtime_host: true` 会话进入 3D PIE，连续注入 `MoveForward` + `MoveRight` + `Jump` + `Shoot` + `Slash` 后，`VanguardHero`（`Player`）在 3D 空间内平滑推进并起跳，弹簧臂相机实时跟随，视口画面与战术 HUD 状态同步刷新，零控制台报错；Outliner 切换至 `Remote` 模式准确列出运行期全部实时实体树与脚本字段。
  - 通过 `Build & Publish Center` 一键导出 `export_win64/SentinelOutpost.exe`、`export_win64/cooked_assets/game.aeropak` 及 Native AOT 工程；二进制校验确认 `game.aeropak` 具备合法 `APAK` 魔数，并完整封装 `meshes/VanguardHero.glb`、`meshes/SentinelBot.glb`、`meshes/OutpostPillar.glb`、`meshes/VanguardHero.glb.import` 与 `textures/Vanguard_Albedo.png.import` 等全部 3D 网格与侧车资产。
  - 直接运行独立进程 `SentinelOutpost.exe --frames 45`，零报错稳定跑满 45 帧，输出 `entities > 0, pak_entries > 0`，退出码 `0`。

---

## 三、 全量问题台账与双仓源码修复定位（Before vs. After）

### 3.1 3D UI 面板有效性、交互便利性与四语一致性台账

| 编号 | 所属模块 | 源码位置 | 修复前现象（Before） | 修复后机制（After） | 状态 |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **3D-UX-01** | glTF 3D 蒙皮资产检视器 | `ui/shell/AssetInspectors.rs`<br>`src/editor/bindings/SessionAssets.cpp` | 仅展示基础网格数字，看不到骨骼挂点（如 `Hand_R`）与动画片段，无法试播动画、修改 `.import` 缩放或一键放入场景。 | 新增 14 参数 `HostSetGltfInspectorExtended(...)`，构建带 3D 旋转预览、骨骼/挂点列表（`_gltfJointsText`）、动态动画片段按钮组与播放控制、`.import` 缩放保存行及全宽 `Instantiate in Scene` 按钮的主题化面板。 | 已闭环 |
| **3D-UX-02** | 3D 视口 NavMesh 与相机菜单 | `ui/shell/ViewportPane.rs`<br>`src/editor/bindings/SessionCommands.cpp` | 视口 Gizmo 菜单无 3D NavMesh 烘焙与线框开关；相机菜单硬编码英文且缺少“对齐选中相机到当前视角”。 | 新增 `HostSetNavMeshGizmoState(enabled, walkableCells)`、`Bake 3D NavMesh`（`bake_navmesh_3d`）、`NavMesh Wireframe`（`toggle_navmesh_gizmos`）与 `Align Selected Camera to View`（`align_camera_with_view`），全部接入本地化词典。 | 已闭环 |
| **3D-UX-03** | Outliner 3D 实体创建子菜单 | `ui/shell/OutlinerPane.rs`<br>`ui/shell/ShellMenusAndModals.rs` | 3D 创建项仅有基础几何体与平行光，缺少点光/聚光、世界环境、3D 角色、导航代理、3D 粒子与世界空间 UI。 | 保留顶层基础几何体兼容性的同时新增紧凑型 `3D Actors & Lighting` 子菜单（确保 `1440×860` 下弹窗不越界），覆盖 7 类常用 3D 实体一键创建。 | 已闭环 |
| **3D-UX-04** | 3D 视口跨面板拖放（DnD） | `src/editor/core/EditorDragDropService.cpp`<br>`src/editor/bindings/SessionCommands.cpp`<br>`AeroEngine`: `aero_runtime_host/main.cpp` | `Viewport` 拖放拒绝 `XAML`/`Audio`/`Sequencer`；拖入带动画 `.glb` 未自动挂载 `Animator3D`。 | 放行 `Gltf`/`XAML`/`Audio`/`Sequencer` 拖入 3D 视口并计算三维射线表面落点：`.glb` 自动附带首段动画 `Animator3D`，`.xaml` 自动配置 `WorldSpace=true, DepthOcclude=true`，`.wav` 默认 `Spatial3D=true`。 | 已闭环 |
| **3D-UX-05** | 表面贴合（Surface Snap） | `src/editor/bindings/SessionViewport.cpp`<br>`src/editor/bindings/SessionCommands.cpp` | 选中 3D 实体或预制体实例时，表面吸附对外部 `.glb` / 预制体包围盒底面高度估算不准。 | 实现预制体与 glTF 包围盒感知的 `snap_selected_to_surface` 向下求交贴合，完整接入 `EditorTransactionBus` 支持单步 Undo/Redo。 | 已闭环 |
| **3D-UX-06** | 四语种词典 100% 零差异对齐 | `ui/Language-{en,zh,jp,ar}.xaml`<br>`ui/shell/*.rs` | 新增 3D 检视器、导航网格、物理设置与创建菜单需要跨英/中/日/阿四语完整覆盖并支持运行时切换。 | 同步新增 53 个本地化键（四语词典均达 **716 键，0 差集、0 重复**），补齐全部 `ApplyLocalized*` 刷新钩子与阿拉伯语 RTL 下 3D 视口 `LeftToRight` 保护。 | 已闭环 |

### 3.2 3D 组件、glTF/材质检视器与项目参数落盘台账

| 编号 | 所属模块 | 源码位置 | 修复前现象（Before） | 修复后机制（After） | 状态 |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **3D-PRM-01** | `ProjectSettings` 3D 物理选择器 | `include/aero_studio/project/ProjectManager.hpp`<br>`src/editor/project/ProjectManager.cpp`<br>`ui/shell/ShellMenusAndModals.rs` | `project.aeroproj` 与项目设置弹窗无 `physicsBackend3D` 配置项，无法在 UI 中切换 `Deterministic` 与 `Jolt`，也不支持 `mouseButtons` 序列化。 | `ProjectSettings` 新增 `physicsBackend3D` 与 `InputActionBinding::mouseButtons` JSON 读写，弹窗新增 `[Deterministic \| Jolt]` 分段按钮与 `HostSetProjectSettings3D` 双向同步。 | 已闭环 |
| **3D-PRM-02** | `GltfPreviewDocument` 与 `.import` 缩放 | `include/aero_studio/bridge/IAssetPreviewProvider.hpp`<br>`src/editor/bridge/AssetPreviewRegistry.cpp`<br>`AeroEngine`: `GltfLoader.cpp` | 缺少对 `.glb`/`.gltf` 骨骼节点、动画采样与 `.import` `scale=` 侧车的解析与双仓消费。 | 实现完整二进制 `.glb` / `.gltf` 几何、骨骼、关键帧采样与 Z-Buffer 软件 3D 预览渲染器；双仓统一读写并消费 `.glb.import` `scale=<float>`。 | 已闭环 |
| **3D-PRM-03** | `.amat` 双仓标志位键名统一 | `src/editor/bindings/SessionCommands.cpp:10645`<br>`src/editor/bindings/SessionAssets.cpp:3008`<br>`tests/.../S2D-02*.e2e.json` | **QA 回归测试捕获**：编辑器旧逻辑写出 `doubleSided` / `alphaBlend`，而引擎 `MaterialAsset.cpp:183` 仅消费 `double_sided` / `alpha_blend`。 | `mat_set_flags` 统一写出引擎原生规范 `double_sided=true` / `alpha_blend=true`，检视器读取同时兼容新旧键名，同步更新 `S2D-02` 磁盘断言并全绿通过。 | 已闭环 |
| **3D-PRM-04** | `Action3D` 启动工程模板升级 | `src/editor/project/ProjectManager.cpp` | `TemplateKind::Action3D` 初始场景与脚本不完整，缺少开箱即用的 3D 角色控制闭环。 | 升级生成完整 v2 `scenes/Main.ascene`（主相机、太阳光、世界环境、带碰撞地板、`PlayerHero3D`）与 0 报错 `scripts/PlayerController3D.rs` 及 3D 输入映射。 | 已闭环 |

### 3.3 双仓 3D 引擎完备性、RealScript 3D SDK、IPC 与独立打包台账

| 编号 | 所属仓库与模块 | 源码位置 | 修复前现象（Before） | 修复后机制（After） | 状态 |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **3D-ENG-01** | 3D 组件反射与 `.ascene` v2 对齐 | `AeroEngine`: `SceneDocument.hpp/.cpp`, `ComponentRegistry.cpp`, `DeterministicPhysics.cpp`, `JoltBackend3D.cpp`<br>`AeroStudio`: `SchemaDocumentHost.cpp` | `Collider3D` 缺少 `Shape`（`Box/Sphere/Capsule`）与 `LayerMask`；`RigidBody3D` 缺少阻尼/弹性/摩擦；`WorldEnvironment` 缺少 `FogColor`；`SequencerPlayer` 旧属性 `Playing` 兼容缺失；`PointLight3D`/`AudioSource`/`UiDocumentMount`/`NavAgent3D` 关键 3D 字段未对齐。 | 双仓严格 1:1 注册字段反射、离线 Schema 与 `.ascene` v2 序列化（含 `signal.*` 信号持久化与 `SequencerPlayer` `PlayOnStart`/`Playing` 兼容），`DeterministicPhysics` 与 `JoltBackend3D` 完整支持胶囊体/球体/盒体碰撞与射线检测。 | 已闭环 |
| **3D-ENG-02** | 3D 弹簧臂相机与 `ParticleEmitter3D` | `AeroEngine`: `EngineWorld.cpp`, `WorldRenderer.cpp`, `SparseSetWorld.cpp`<br>`AeroStudio`: `SchemaDocumentHost.cpp` | 3D 第三人称相机需手写脚本硬算防穿墙；缺少原生 3D 粒子发射器组件与渲染管线。 | `CameraComponent` 原生支持 `FollowTargetId`/`ArmLength`/`SocketOffset`/`SpringCollision` 射线防穿墙平滑跟随及无万向节锁 YXZ 欧拉角往返；新增 11 字段 `ParticleEmitter3D`，在 D3D11 与 SW 渲染器中绘制深度测试面向相机广告牌粒子。 | 已闭环 |
| **3D-ENG-03** | 3D 鼠标输入与单一真源脚本 SDK | `AeroEngine`: `EngineWorld.cpp`, `PlayerMain.cpp`, `aero_runtime_host/main.cpp`<br>`AeroStudio`: `EngineScriptSdkManifest.hpp`, `SessionPlayAndDebug.cpp` | 缺少 Win32 / PIE 鼠标按键与位移增量转发；双仓缺少 `LookAt3D`、`OverlapSphere3DFirst`、`Raycast3DDistance`、3D 动态灯光与粒子脚本接口。 | 打通 `PlayerMain` Win32 鼠标事件与 `aero_runtime_host` `"feed_mouse"` RPC；双仓 1:1 新增 9 个 `Aero.Engine` 3D 函数与 `Aero.Behavior` 方法，全量 5 个 3D 关卡脚本 CLI LSP 0 错误通过。 | 已闭环 |
| **3D-ENG-04** | 编译期跨模块值类型符号闭环 | `AeroStudio`: `src/editor/bindings/SessionCommands.cpp:635, 10754-10850` | **QA 集成构建捕获**：`align_camera_with_view` 引用未声明的 `cameraOrthoHalfHeight_`，glTF 命令回调对值类型 `activeGltfDoc_` 误用指针 `->` 与 `!` 运算符。 | 由 `@qa-gate` 精确定位上报 `@studio-bridge` 修复（改用 `cameraPos_/cameraTarget_` 计算正交半高及 `activeGltfLoaded_` + `.` 成员访问），实现双仓 Release `/W4 /WX` **0 错误 0 警告**构建。 | 已闭环 |
| **3D-ENG-05** | `.glb`/`.gltf` 及侧车 `.aeropak` 独立打包 | `AeroStudio`: `src/editor/assets/AssetDatabase.cpp`, `src/editor/publish/ProjectAotPackager.cpp` | 独立导出时需确保 `.ascene` 与 `.amat` 可达的所有 `.glb`/`.gltf` 网格及 `.glb.import`/`.png.import`/`.bin` 侧车完整入包。 | 补齐 3D 网格引用图遍历与侧车文件自动随包写入 `game.aeropak`，`SentinelOutpost.exe` 独立进程挂载 VFS 后完整加载全部 3D 角色、材质、音效与启动关卡。 | 已闭环 |

---

## 四、 自动化测试门禁与真机验证结果

### 4.1 AeroEngine CTest 套件（Release, `/GR-` Zero-RTTI, `/W4` 0 Warnings）
- 执行目录：`C:/Projects/AeroEngine/build`
- 通过率：**3 / 3 (100% PASS，总耗时 6.04s)**
  1. `engine_slim_no_rtti_tests` — **Passed** (2.27s)
  2. `engine_runtime_physics_audio_tests` — **Passed** (1.44s)
  3. `engine_ipc_host_tests` — **Passed** (2.32s)

### 4.2 AeroStudio CTest 套件（Release, Layer 1–4 全模块, `/W4 /WX` 0 Warnings）
- 执行目录：`C:/Projects/AeroStudio/build`
- 通过率：**8 / 8 (100% PASS，总耗时 281.09s)**
  1. `foundation_and_schema_dom_tests` — **Passed** (0.20s，含新增 `TestStudio3DSchemaParityAndAction3DTemplate` 3D Schema、`ParticleEmitter3D`、`Jolt`/`mouseButtons` 与 `Action3D` 模板编译校验)
  2. `editorkit_workbench_tests` — **Passed** (5.01s)
  3. `bridge_spi_and_ipc_host_tests` — **Passed** (16.09s)
  4. `authoring_controllers_tests` — **Passed** (0.70s)
  5. `debugger_aot_and_plugins_tests` — **Passed** (27.17s)
  6. `studio_workbench_e2e_tests` — **Passed** (228.17s)
  7. `motion_editor_c99_test` — **Passed** (0.08s)
  8. `motion_editor_live_patch_tests` — **Passed** (0.48s)

### 4.3 Unified Workbench E2E 测试矩阵（含 `INFRA`、`S2D` 回归与新增 `S3D` 五角色旗舰套件）
- **全仓 Schema 静态校验（`--ValidateSuite`）**：**224 / 224 项规范全部通过（0 错误，耗时 0.01s）**，所有测试均运行于 `%TEMP%/aerostudio_unified_e2e/` 隔离沙盒工作区并通过 `file_not_modified_in_repo` 仓库零污染哈希校验。
- **基线冒烟与 2D 全角色回归套件**：
  - `INFRA-01`、`INFRA-02`（CLI 无头冒烟与驱动器探针渲染）— **2 / 2 PASS (19.02s)**
  - `S2D-01..05`（`2d_cyber_knight` 五角色全链路回归）— **5 / 5 PASS (117.61s)**
- **新增 3D 五大工作室角色旗舰套件（`tests/unified_workbench_e2e/specs/studio_3d_showcase/`，5 / 5 PASS，总耗时 185.39s）**：
  1. **`S3D-01_level_designer_lighting_navmesh_and_3d_dnd.e2e.json`** — **PASS (37.97s)**：连接 `aero_runtime_host` 打开 `SentinelOutpost.ascene`，验证 `WorldEnvironment`（`Exposure`/`FogDensity`/`FogColor`/`BloomIntensity`）与 `DirectionalLight3D`/`PointLight3D/CastShadows` 落盘往返、`bake_navmesh_3d`（`walkableCells > 0`）+ `toggle_navmesh_gizmos`、`snap_selected_to_surface` 表面吸附及单步 Undo/Redo、`align_camera_with_view` 相机对齐，以及 `OutpostPillar.glb` 与 `HoloTerminal.xaml`（`WorldSpace=true`）3D 视口拖放实例化。
  2. **`S3D-02_tech_artist_gltf_rig_pbr_shader_and_3d_audio.e2e.json`** — **PASS (30.55s)**：检视 `VanguardHero.glb`（`HostGetInspectedAssetKind == "MeshGltf"`、非零顶点/面数、骨骼挂点 `Hand_R`、5 段动画切换试播、`.glb.import` `scale=1.25` 往返与 `gltf_instantiate_in_scene` 自动挂载 `Animator3D`），验证 `PulseShield.agraph` GLSL 代码生成、`VanguardArmor.amat` 跨资产重选不重置，以及 `PulseShot.wav` 动态 PCM 峰值与 `AudioSource` `Spatial3D`/`MaxDistance` 持久化。
  3. **`S3D-03_programmer_jolt_character3d_navai_and_lsp.e2e.json`** — **PASS (18.76s)**：验证 `ProjectSettings` 切换 `physicsBackend3D`（`Deterministic -> Jolt`）并写回 `project.aeroproj`、`SentinelAI.agraph` 生成 `OnEnter*`/`OnTick*` 状态机钩子、`VanguardController.rs` 热重载 0 错误、`aero_studio.exe --lsp-stdio` 对 `scripts/` 下全部 5 个 3D 脚本返回 **0 条错误诊断**，以及 `Action3D` 模板完整性门禁。
  4. **`S3D-04_ui_designer_worldspace_xaml_hud_and_4lang_i18n.e2e.json`** — **PASS (50.83s)**：验证从 3D 主场景先后下钻 `HoloTerminal.xaml` 与 `OutpostHud.xaml`（面包屑深度 `2 <-> 1 <-> 2`）、开启 3D `Live Backdrop`、绑定 `OutpostHudPreview.json`、切换 `Victory` 视觉状态，以及 `en -> zh -> jp -> ar -> en` 五次实时切换下 5 槽位零重叠布局与四语词典 **716 键 0 差集**校验。
  5. **`S3D-05_qa_pie_3d_combat_puzzle_and_standalone_export.e2e.json`** — **PASS (47.00s)**：连接真实 `aero_runtime_host.exe` 执行 3D PIE（注入 `MoveForward` + `MoveRight` + `Jump` + `Shoot` + `Slash`，实测主角显著 3D 位移、视口与战术 HUD 同步刷新、`Remote` 大纲树检视全部实时实体且 0 报错），一键导出 `export_win64/SentinelOutpost.exe` + `cooked_assets/game.aeropak`（校验 `APAK` 魔数及 `.glb` + `.import` 侧车入包）与 Native AOT，并实机执行 `SentinelOutpost.exe --frames 45` 验证 `entities > 0, pak_entries > 0` 且退出码为 `0`。

---

## 五、 下一阶段演进建议（Next-Phase Roadmap）

1. **多区域分层 NavMesh 跳跃链接（Off-Mesh Links）与动态障碍物局部重烘焙**：
   当前 `NavMesh3D` 已打通编辑期一键烘焙、视口线框可视化与运行期 `NavAgent3D` 寻路闭环；下一阶段可引入跨高低台跳跃点（`OffMeshLink3D`）组件与针对动态开关门（如 `ForceGate`、`EnergyBridge`）的脏区块（Tile-based）增量毫秒级局部重烘焙。
2. **glTF 3D 检视器挂点可视化拖拽微调（Interactive Socket Offset Gizmo）**：
   当前检视器已完整解析并高亮骨骼关节（如 `Hand_R`、`Muzzle`），场景中可通过 `Animator3D/AttachBoneName` 绑定子实体；后续可在 glTF 检视器内直接提供预览挂件（Preview Attachment Mesh）槽位与局部偏移旋转微调滑杆，方便技术美术在资产检视阶段零进场景调校武器握持角度。
3. **3D 后处理体积（Post-Process Volume）区域混合**：
   当前 `WorldEnvironment` 提供全局天空、雾效、HDR Bloom、SSAO 与 FXAA 参数；针对包含室内走廊与室外停机坪的大型 3D 关卡，后续可扩展带盒体包围盒与 `BlendDistance` 权重的局部 `PostProcessVolume3D`，在角色穿过区域边界时平滑过渡曝光度与雾色氛围。
4. **D3D11/SW 双后端网格实例化（Instanced Static Mesh）合批**：
   对于前哨走廊中大量重复摆放的模块化立柱（`OutpostPillar.glb`）与地板构件，可在 `WorldRenderer` 中按 `(MeshAssetId, MaterialAssetId)` 自动聚类提交 Hardware Instancing，进一步降低百级以上模块化建筑实体的 Draw Call 开销。
