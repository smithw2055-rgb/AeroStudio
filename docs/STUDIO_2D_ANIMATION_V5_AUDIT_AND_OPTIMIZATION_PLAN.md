# AeroStudio & AeroEngine 2D 动画引擎与设计器深度审查报告及 `.anim2d v5` 优化架构蓝图

> **文档状态**：定稿（经 `/grill-me` 架构对齐确认，并直接作为 Phase 1–4 重构施工蓝图）  
> **审查范围**：`AeroEngine::Anim2D` 运行时 / 资产 / 渲染集成 + `AeroStudio` Anim2D 设计器 + 与 `UnifiedMotionRuntime` (`.amob`) 的解耦边界  
> **目标品类**：2D 横版动作 / 类银河恶魔城 + 俯视角 ARPG / RTS（精灵帧 + 局部 F-Curve + 挂点换装 + 战斗判定 + 多朝向）  
> **对标标杆**：Unity（Animation / Animator / 2D Sprite）、Unreal PaperZD、Godot（AnimationPlayer / AnimationTree）、Aseprite、Spine  
> **演进策略**：升级至 `@aero-anim2d version=5`（解析器向后兼容 v3/v4 自动迁移），允许彻底重构 C++ 内部 ABI 与设计器架构，并同步迁移仓内示例与测试。

---

## 一、 审查结论摘要（Executive Summary）

`Anim2D` v4 已搭建出非常有价值的领域概念骨架（单周期时间轴 + 顶部方向罗盘、Actor2D 一体化资产、Slots/Skins/Equips、Hitbox/Hurtbox/Hitstop/Cancel Window、多层状态机与 BlendSpace）。但在代码级穿透审计后，我们在 **引擎内核** 与 **设计器工作台** 发现了 **四大类结构性问题**：

1. **引擎侧“名义零分配、实则每帧高频堆分配”与状态机/混合语义缺陷**：
   - `Anim2DEvaluatedVisual` / `Socket` / `Audio` / `Window` 携带 4–8 个 `std::string`，每帧求值 `clear()` 后重建拷贝，百人同屏即产生数万次/秒堆分配；
   - 多层状态机的 `effWeight` 被错误二值化（`>= 0.5f`），`Additive` 混合变成“重复追加精灵”而非增量叠加，Overlay 层完全没有 Crossfade；
   - `BlendSpace1D` / `2D` 仅为离散最近邻跳切（无真正混合）；`AnyState` 优先级被压在普通跃迁之后且过渡期间无法打断；
   - `WorldRenderer` 对 `Animator2D` 缺少 2D 视锥剔除、硬编码 `32.0f` 像素对齐、法线/自发光贴图每帧绕过缓存做路径拼接、切片按字符串线性扫描；`EngineWorld` 播放音效丢弃 `pitch` 且音频曲线运行时不生效。
2. **数据模型三层重叠导致 Dope Sheet 与 F-Curve 互相打架**：
   - 视觉/挂载轨同时存在 `vframe` + `dirOverrides`、打包关键帧 `Anim2DTrackKeyframe`（无 Bezier 手柄）、分通道曲线 `Anim2DCurveTrack`（运行时静默覆盖前者），导致时间轴只能编辑残缺关键帧，而真正强大的 F-Curve 在 UI 中完全不可见。
3. **设计器存在大量“半接线 / 伪工具”与巨石文件耦合**：
   - `MotionAuthoringController`（~8,200 行）仍强耦合 `.amob` 与 `.anim2d`（40+ `if (IsAnim2d())` 分支，`.anim2d` 甚至走 `SaveAmobFile()`）；
   - `Anim2DAuthoringPane.rs`（6,521 行）与 `MotionAndAnimationDeckPane.rs`（5,010 行）、`AnimStateMachinePane.rs`（2,400 行）将数百个平铺状态数组堆在同一个 `partial class StudioShell` 上；
   - `Anim2DV4ProToolsPane.rs` 名为专业工具，实际全是硬编码预设弹窗（如 `Opacity=1.0/0.0`、`RootX=0.6`、`0.8x/1.25x`、A/B 硬编码 `15%–85%` 且标尺不绘制）；
   - `BlendSpace1D`、`SubStateMachine`、`Layer CRUD & TrackMask`（UI 竟硬编码假标签 `"Mask: [UpperBody / FX]"`）、`Transition priority/interrupt/window()`、10 个已注册 v4 命令在 UI 中断连或只读；时间轴播放静音、无多选框选、Ctrl+C/V 调 `.amob` 空句柄崩溃、Sprite 舞台无旋转/缩放/Pivot Gizmo、隐藏 Hitbox 仍拦截点击。
4. **舞台渲染双口径分叉与编辑器性能风暴**：
   - `Anim2DSyncMask` 完全是死代码，拖拽 1 像素即触发 7 面板全量销毁重建 + 整份 `Anim2DControllerAsset` 深拷贝 + 3 重跨边界序列化；
   - 舞台 100% CPU 像素循环软件光栅化（`StageGuideConfig::useGpuPreviewHost` 为死代码），无法预览 2D 法线光照/Emissive/材质混合，且与 `WorldRenderer` 在 PPU 和 `.import` Pivot 取值上存在分叉。

---

## 二、 全量缺陷与瓶颈诊断台账（基于源码实证）

### 2.1 AeroEngine 引擎运行时与渲染器缺陷

| 编号 | 模块与源码定位 | 现状问题（Evidence） | 影响 |
| :--- | :--- | :--- | :--- |
| **ENG-A01** | `Anim2DRuntime.hpp:34-127`<br>`Anim2DRuntime.cpp:478-810` | `Anim2DEvaluatedVisual/Socket/Audio/Window` 含大量 `std::string`；每次 `EvaluateClipIntoPose` `clear()` 销毁堆内存再逐字段拷贝字符串，装备节点还每帧拼接 `"equip:" + eq.mountName`。 | 违背零分配目标，RTS/ARPG 500+ 单位同屏严重拖慢主线程并造成内存碎片。 |
| **ENG-A02** | `Anim2DRuntime.cpp:1973-2012` | Overlay 层权重 `effWeight >= 0.5f` 被二值化：`Override` 权重 `< 0.5` 时跌入 `appendMode` 导致精灵重复叠加；`Additive` 模式未做增量变换叠加而是直接追加重复精灵；Overlay 层无 Crossfade；全量 `Override` 会覆盖 `currentStateName`/`clipName` 与底层 Hurtbox。 | 上下身分层、受击叠加闪烁、平滑权重过渡与权重动画完全失真。 |
| **ENG-A03** | `Anim2DRuntime.cpp:364-417` | `BlendSpace1D` 与 `BlendSpace2D` 仅做最近邻离散 Clip 切换，不做任何权重插值混合。 | 移动速度/方向平滑过渡（如加速倾角、缩放/挂点/曲线过渡）硬切无平滑感。 |
| **ENG-A04** | `Anim2DRuntime.cpp:1694-1715` | `AnyState` 跃迁永远排在当前状态 `outgoingTransitions` 之后，忽略 `priority` 跨组比较；且过渡进行中（`inTransition`）完全不检查 `AnyState`（即使 `interruptSource == Both`）。 | 高优先级 `Hurt`/`Die` 无法在动作过渡期或与普通跃迁竞争时即时打断。 |
| **ENG-A05** | `Anim2DAsset.hpp:203-265`<br>`Anim2DRuntime.cpp:600-641` | 视觉/挂载轨同时存在 `vframe`、`keyframes`（打包变换）与 `curves`（分通道曲线）三套叠加/覆写规则，交互语义晦涩且不可预测。 | 引擎维护复杂度倍增，设计器无法统一 Dope Sheet 与 Curve Editor。 |
| **ENG-A06** | `Anim2DRuntime.cpp:1462,1528,1762-1765`<br>`Anim2DRuntime.hpp:180-206` | `StepDeterministic` 每帧无条件 `poseDirty = true`（即使 `OneShot` 已结束）；`Sleeping` 判定漏检 `AnyState` 跃迁；`Anim2DInstanceSnapshot` 缺失 `rootMotionDelta`、`activeSkin`、`hasForcedFrame` 等字段；`exitTimeNormalized` 被钳死在 `[0,1]` 无法支持多循环退出。 | 静态/结束动画白做求值；格斗回滚快照不完整；状态机表达能力低于 Unity。 |
| **ENG-A07** | `WorldRenderer.cpp:2328-2473`<br>`SpriteBatch2D.cpp:125-128,318` | `Animator2D` 渲染路径缺失 2D 视锥剔除（`isSpriteVisible` 仅用于普通 Sprite）；`pixelSnap` 硬编码 `32.0f` 而非 PPU；`normalTex`/`emisTex` 每帧绕过缓存调用 `ResolveAssetPath`；`FindSlice` 逐字符串线性扫描；子 `.anim2d` 装备每帧栈分配 `Anim2DEvaluatedPose`。 | 大地图 2D 单位大量离屏提交，合批效率受限，非 32 PPU 像素画对齐错位。 |
| **ENG-A08** | `EngineWorld.cpp:4858-4884,5082,5178-5189` | `ScriptHookPlayAudio` 丢弃 `fa.pitch` 且音频曲线运行时未消费；`SyncAnimator2DEntity` 每帧对所有实例强制调用 `GetEvaluatedPose`（唤醒未改动的延迟求值）；`AttachEntityAnimator2D` 未接入可选自动 Root Motion 位移应用。 | 音频 pitch 变调与包络失效，延迟求值优化在 `EngineWorld` 层被抵消。 |

### 2.2 AeroStudio 设计器架构、功能与性能缺陷

| 编号 | 模块与源码定位 | 现状问题（Evidence） | 影响 |
| :--- | :--- | :--- | :--- |
| **STD-A01** | `MotionAuthoringController.hpp/.cpp`<br>`Anim2DAuthoringBridge.cpp` (~8,200 行) | `.anim2d` 寄生于 `.amob` 控制器，40+ `if (IsAnim2d())` 分支，保存仍走 `SaveAmobFile()`，View 结构强行借用 `.amob` 丢失 Bezier 信息。 | 双格式互相牵绊，任何一方演进都引发大面积回归风险。 |
| **STD-A02** | `Anim2DAuthoringPane.rs` (6,521 行)<br>`MotionAndAnimationDeckPane.rs` (5,010 行)<br>`AnimStateMachinePane.rs` (2,400 行) | 三个巨石文件全部挂载于同一 `partial class StudioShell`，数百个平行数组平铺管理状态。 | 极难维护、极易产生状态不同步与局部数组越界。 |
| **STD-A03** | `Anim2DV4ProToolsPane.rs:74-354`<br>`SessionCommands.cpp:8617-8865` | F-Curve、Bulk、Matrix、A/B Loop、`+BS1D`/`+SubSM`/`+WinC` 全为硬编码预设按钮（含错误标签 `"Key TintR = 1.0 / ScaleX = 1.15"` 与写死 `transitionIndex=0`）；10 个已注册 v4 命令零 UI 调用；Layer CRUD / TrackMask 无命令注册。 | 美术无法真正调曲线、配皮肤矩阵、拖 A/B 区间、编 BlendSpace1D 或 SubSM。 |
| **STD-A04** | `MotionAndAnimationDeckPane.rs:3741,4065,4545-4596`<br>`Anim2DAuthoringPane.rs:6043` | 曲线面板显式屏蔽 Anim2D；Timeline 无多选框选与整体变速拉伸；Ctrl+C/V/Delete 调 `.amob` 空句柄失效；Layer 面板硬编码假文案 `"Mask: [UpperBody / FX]"`；SubSM 扁平堆叠且 `@Exit` 跃迁被静默丢弃。 | 专业动画编辑高频操作大面积断链。 |
| **STD-A05** | `SessionViewport.cpp:1525-2022,4214-4308` | 舞台 100% CPU 像素循环光栅化（`useGpuPreviewHost` 为死代码），无法预览法线/自发光/混合；PPU 与 `.import` Pivot 口径与 `WorldRenderer` 不一致；Sprite 仅支持平移无旋转/缩放/Pivot Gizmo；隐藏 Hitbox 仍拦截点击。 | 设计器与真机观感割裂，调动画手感远落后于 Spine/Unity/Aseprite。 |
| **STD-A06** | `SessionAuthors.cpp:3364-3863,4133`<br>`Anim2DAuthoringPane.rs:2939-3375,4242-4395` | `Anim2DSyncMask` 死代码，每像素拖动重建 7 个面板 + 深拷贝整份资产；每帧重绘分配 6 个数组并查表 35+ 次主题色；Timeline 三重序列化；拖拽 Undo 存在双重入栈与合并不断链 Bug；时间轴播放完全静音（手动 SFX 仅靠 Win32 `PlaySoundW`）。 | 大资产编辑明显掉帧、撤销栈脏乱、音画对点无法工作。 |

---

## 三、 行业标杆对标矩阵（Benchmark vs. Pro Engines & Tools）

| 能力维度 | Unity (Animation + Animator + 2D) | Unreal PaperZD | Godot (AnimationPlayer + Tree) | Aseprite / Spine | AeroStudio Anim2D 当前 | **AeroStudio Anim2D v5 目标** |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **运行时内存与批处理** | Native C++ 零分配求值 + SRP Batcher + 视锥剔除 | Flipbook + StateMachine 轻量求值 | TypedArray + Server 批处理 | Spine: 零分配 Slot/Attachment 索引池 | 每帧堆分配 `std::string`，无 2D 视锥剔除 | **POD + `string_view`/索引池真零分配 + 视锥剔除 + PPU 精准对齐 + 缓存法线/自发光** |
| **多方向 2D 角色** | 需手工建 N 套 Clip + BlendTree | Multi-directional Flipbook 映射 | 手工配 BlendSpace2D | Aseprite Tags / 手工拆图 | **差异化强项**：单周期 + 方向罗盘 + `{dir}` 模板 + `by_dir` 插值 | **保留并强化**：统一方向覆写、Turntable、批量多向切片向导与稀疏预览标记 |
| **帧条 + F-Curve 统一** | Dope Sheet ↔ Curves 同源切换，全属性 Bezier | 仅帧序列 + Notify | 全属性 Track + Bezier Curve Editor | Spine: Dopesheet ↔ Graph 双视图 | 三套模型打架，Curve Editor 被屏蔽 | **废弃 `Anim2DTrackKeyframe`，Sprite Strip + 统一 F-Curve，Dope Sheet ↔ Graph 双视图** |
| **状态机 / 分层 / 混合** | 多层权重 + AvatarMask + BlendTree 1D/2D + SubSM + AnyState 优先级 | AnimSequence + Notify + 分层覆盖 | AnimationNodeBlendTree + StateMachine 嵌套 | Spine: 多 Track Alpha 混合 + Additive | Layer 权重二值化、Additive 错乱、BS1D/SubSM 断连 | **真权重混合 + 真 Additive 叠加 + 全层 Crossfade + BS1D/2D 加权混合 + SubSM 下钻面包屑** |
| **战斗帧数据与回滚** | 需第三方插件/自研 | Notify State 窗口 | Call Method + Area2D | 需自研 | **差异化强项**：原生 Hitbox/Hurtbox/Hitstop/Window + Trigger 缓冲 | **完善确定性快照（全状态无遗漏）、多循环 ExitTime、AnyState 真优先级打断** |
| **设计器舞台与交互** | GPU 同源 SceneView + Move/Rotate/Scale/Pivot Gizmo | 视口实时渲染 + Socket 拖拽 | GPU 同源 2D Viewport + 自由 Gizmo | 棋盘格/像素网格/多帧洋葱皮/框选变速 | 纯 CPU 软件光栅 + 仅平移 + 无多选 | **GPU 同源预览宿主 + 同口径 CPU 回退 + 全套矢量 Gizmo + 框选/变速拉伸 + 实时音频同步** |

---

## 四、 `.anim2d v5` 分阶段重构架构路线图

### Phase 1：AeroEngine 底座 v5 零分配内核与语义缺陷根治（本次立即执行）
1. **`.anim2d v5` 统一数据模型与向后兼容迁移**：
   - 升级 `kAnim2DFormatVersion = 5u`，解析器无缝兼容 `version=3/4`，读取旧版 `kf` 行时自动无损迁移为对应通道的 `Anim2DCurveTrack`（`PosX/PosY/RotationDeg/ScaleX/ScaleY/Volume`），序列化输出干净的 v5 文本；
   - 在 `Anim2DVisualTrackDef` / `Anim2DMountDef` / `Anim2DAudioDef` 中清理冗余的 `Anim2DTrackKeyframe` 主路径（保留解析兼容迁移函数），所有连续动画属性统一由 `curves`（支持完整三次 Bezier 控制柄）驱动；
   - `RebuildLookup()` 预编译全部槽位索引、挂载父索引、方向模板哈希与静态帧标记。
2. **真零分配运行期 Pose（`Anim2DEvaluatedPose`）**：
   - `Anim2DEvaluatedVisual`、`Anim2DEvaluatedSocket`、`Anim2DEvaluatedAudio`、`Anim2DEvaluatedWindow` 及 `Anim2DEvaluatedPose` 全部去除 `std::string`，改用零分配 `std::string_view`（指向不可变 `Anim2DControllerAsset` 或实例稳定覆写表，避免每帧 `"equip:" + name` 拼接与任何堆内存分配）；
   - `Anim2DEvaluatedPose` 内部 `std::vector` 复用容量（`clear()` 零析构、零释放）。
3. **多层状态机、混合空间与确定性内核修复**：
   - **真权重混合 & 真 Additive 叠加**：`Override` 支持 `(0, 1)` 连续权重对 Transform/Tint/Opacity/Emissive/Sockets 平滑插值；`Additive` 对同名轨道执行真实增量叠加（`+dx/+dy/+dRot/*scale`），不再重复追加精灵；所有层统一支持 Crossfade；
   - **`BlendSpace1D` / `BlendSpace2D` 真加权混合**：1D 区间两点相位同步线性混合，2D 反距离加权（Top-3）相位同步混合，主权重决定离散切片，连续通道与挂点平滑插值；
   - **`AnyState` 统一优先级与打断**：跨 `outgoing` 与 `AnyState` 按 `priority` 统一择优；过渡期间当 `interruptSource` 允许时支持 `AnyState` 打断；支持 `exitTimeNormalized > 1.0f` 多循环退出；
   - **完善 `Sleeping` 与 `CaptureSnapshot`/`RestoreSnapshot`**：所有参数/皮肤/朝向/层权重变更正确唤醒休眠，`OneShot` 结束后不再每帧置脏；快照补齐 `rootMotionDelta`、`activeSkin`、`hasForcedFrame`、`idleState`；
   - **音频曲线求值**：触发音效时按当前时间采样 `Volume`/`Pitch` 曲线写入 `Anim2DFiredAudio`。
4. **`EngineWorld` & `WorldRenderer` 集成提速与修正**：
   - `WorldRenderer` 补齐 `Animator2D` 2D 正交视锥剔除、改用真实 PPU 像素对齐、将 `normalMap`/`emissiveMap` 纳入 `fastAnim2dTexCache_`、为 `.import` 切片引入哈希快速查找 `FindSliceByHash`、复用 `subPose` 成员缓冲避免栈分配；
   - `EngineWorld` 仅在脏或切换状态时同步 `SpriteRenderer2D`、`PlayAudio` 透传 `pitch`（并保留可选自动 RootMotion 应用通道）。

### Phase 2：AeroStudio 控制器彻底解耦与数据层性能重构
1. **彻底拆分 `Anim2DAuthoringController`（独立于 `MotionAuthoringController`）**：
   - 将 `Anim2DAuthoringBridge.cpp`（3,266 行）+ `Anim2DV4AuthoringService` 合并重构为独立的 `Anim2DDocumentController`，从 `MotionAuthoringController` 中移除全部 40+ `if (IsAnim2d())` 与 `SaveAmobFile()` 借道逻辑；
   - 建立专属 `Anim2DTransactionCommand`（细粒度增量命令，不再在拖拽每像素深拷贝整份 `Anim2DControllerAsset`）并修复拖拽松手双重 Undo 与 `BreakCoalesceChain()` 断链 Bug。
2. **启用 `Anim2DSyncMask` 按需局部刷新**：
   - 将 `SyncMotionToUi()` 拆分为 `SyncAnim2D(Anim2DSyncMask)`，拖帧边/拖关键帧/拖舞台 Gizmo 仅刷新 `Stage | Timeline` 或 `Stage | Inspector`，彻底消除 7 面板重建风暴；移除 Timeline 三重冗余序列化。
3. **补齐全部后端命令契约**：
   - 注册 `anim2d_add_layer` / `anim2d_remove_layer` / `anim2d_set_layer_track_mask` / `anim2d_set_layer_blend_mode`、多选关键帧的 `anim2d_copy_keys` / `anim2d_paste_keys` / `anim2d_delete_keys` / `anim2d_scale_keys`、以及全套 F-Curve CRUD 命令。

### Phase 3：专业级设计器 UI 拆分与全链路交互升级
1. **拆分巨石 UI（6,521 行 → 模块化组件）**：
   - 将 `Anim2DAuthoringPane.rs` 拆分为 `Anim2DNavigatorPane.rs`（Actor2D 树 + Layers + BlendSpaces + Clips）、`Anim2DTimelinePane.rs`（Dope Sheet + 标尺 + A/B 拖拽手柄 + 多选框选/变速拉伸）、`Anim2DCurveGraphPane.rs`（真正的可交互 Bezier F-Curve 曲线编辑器）、`Anim2DSkinMatrixPane.rs`（真实 `Slot × Skin × Equip` 矩阵）、`Anim2DInspectorPane.rs`。
2. **升级状态机与混合空间编辑器**：
   - `SubStateMachine` 支持双击下钻与顶部面包屑（`Base > CombatSubSM`），正确渲染 `@Exit` 节点；
   - `BlendSpace1D` 补齐 1D 轴交互画布与拖拽试听点；
   - 过渡侧栏开放 `priority`、`interruptSource`、`fade` 与 `window(Kind, Tag)` 完整编辑；Layer 列表展示真实 `trackMask` 复选器与实时权重滑块。
3. **完善音画同步与渲染缓冲**：
   - 时间轴播放对接跨平台引擎音频混音预览（支持音量/音高与多格式）；`RenderAnim2dFrameStrip` 缓存轨道行布局与主题色，做到 60fps 零额外分配重绘。

### Phase 4：GPU 同源舞台预览 + 矢量 Gizmo 完整直编 + 全量回归
1. **接入 GPU 预览宿主 + 同口径 CPU 回退**：
   - 激活 `StageGuideConfig::useGpuPreviewHost`，通过 `WorldRenderer` / `LightRhi` 离屏渲染 Anim2D 舞台（100% 还原 2D 法线光、点光源、Emissive 辉光、Additive/Multiply 混合与 MaskTint），并统一 CPU 回退路径的 PPU 与 `.import` Pivot 规则；
2. **完整舞台直编 Gizmo**：
   - 为 Visual 轨道补齐移动/旋转/缩放/Pivot 拖拽手柄，接入可配置 `OnionSkinConfig` 与 `StageGuideConfig` 浮层工具条，修复隐藏碰撞盒仍拦截鼠标命中的 Bug；
3. **双仓全量测试与样板升级**：
   - 升级 `examples/2d_cyber_knight/anims/CyberKnight.anim2d` 至纯净 v5 格式，补齐零分配/多线程/多选/曲线/GPU 预览 CTest 与 Unified Workbench E2E。
