# AeroStudio 2D 动画系统深度审查与设计师向重设计蓝图

> **文档定位**：基于对 AeroStudio 现有源码与 `examples/2d_cyber_knight` 实战工程的穿透式审查，并结合设计师工作流对齐决议，提出**「直观、渐进、专器专用」**的下一代 2D 动画系统架构与 UI/UX 重构方案。

---

## 一、 现状诊断：为什么现在的系统“过于复杂、非常不直观”？

在走查 `ui/shell/MotionAndAnimationDeckPane.rs`、`src/editor/motion/Anim2DAuthoringBridge.cpp`、`src/editor/bindings/SessionAuthors.cpp`、`ui/shell/AssetInspectors.rs` 与 `examples/2d_cyber_knight` 后，当前系统的复杂度并非源于“功能太强”，而是源于**三种截然不同的心智模型被强行塞进了同一套 Rive 矢量骨骼 UI 外壳中**。

### 1.1 源码级核心症结台账

| 症结域 | 当前源码现状（Verified Findings） | 设计师真实体感痛点 |
| :--- | :--- | :--- |
| **三重概念混杂与硬桥接** | `MotionAuthoringController` 同时承载 `.amob`（Rive 矢量骨骼）与 `.anim2d`（2D 精灵帧控制器）；`Anim2DAuthoringBridge.cpp` 将 `Body` 强行伪装成 `kind=4` Slot 节点、将 `Socket` 伪装成 `kind=3` 骨骼、将序列帧投影成 `SpriteFrames` 数值关键帧（`scalarValue = frameIndex`）。 | 做个简单的像素跑跳帧动画，却要面对 `Artboard 512×512`、骨骼层级树和“轨道/关键帧”术语，认知门槛极高。 |
| **重型骨骼 Chrome 压垮轻量帧动画** | `BuildMotionStagePane()` 默认渲染 8 个垂直工具（`Select V`、`Bone B`、`IK I`、`Pen P`、`Mesh M`、`Weight W`、`Physics S`、`Hitbox C`）；`BuildSharedTimelineCenterPane()` 右侧固定挂着 `224px` 的 Cubic Bezier 曲线与 Spring 物理面板（`_animSpringPanel`）。 | `.anim2d` 切帧根本不用钢笔、网格变形、权重刷、贝塞尔曲线和弹簧参数，这些常驻控件既占空间又制造强烈干扰。 |
| **有时间轴、无“帧视觉”** | `RenderAnimTimelineDopeSheet()` 里 `SpriteFrames` 轨道只画 `22px` 高的纯色矩形并印上文本（如 `"KnightHero"`）；选切片需在右侧 Inspector 的 `Anim2D/Frame/0/0/Slice` 手敲字符串，Texture Slicer 里切片入口按钮还错误标注为 `"To .amob"`（实际底层 `motion_import_atlas_slices` 默认格式已是 `anim2d`）。 | 看不到每一帧长什么样，无法在编辑器内直观预览图集并点选/拖拽加帧，调动画节奏像在填配置表。 |
| **状态机被挤在 `240px` 窄缝** | `MotionAndAnimationDeckPane.rs` 底部布局写死为 `"240,4,*,4,224"`：左栏 `240px` 要塞 `SM: Base`、`Layer`、`+State`、`+Trans`、`+Cond`、`Force`、`Labels` 共 7 个控件（标题被截断到 `MaxWidth = 56px`），中间状态机图几乎施展不开。 | 超过 3 个状态（如 `Idle / Run / Jump / Slash / Hurt`）就互相遮挡，拉线与看条件极度吃力。 |
| **右侧 Inspector 9 卡轰炸与高级参数前置** | `SyncMotionContextInspectorToUi()` 打开 `.anim2d` 时一次性堆出 9 张卡片（`MotionArtboard`、`Anim2DActor`、`Anim2DClip`、`Anim2DFrame`、`Anim2DEvents`、`Anim2DMaterial`、`Anim2DSocket`、`State Machine Inputs`、`MotionCollider`），并把 `Dir 16 (S)` 与 `Preview Dir (0..31)` 常驻在顶栏与首卡。 | 90% 横版/单向 2D 游戏用不到 32 方向和 `DirSlot`，却天天被 `Dir 16`、`PPU`、`YSort` 和裸浮点属性轰炸。 |
| **场景实体与动画绑定割裂** | 如 `NeonRuins.ascene` 所示，`CyberKnightHero` 挂 `SpriteRenderer2D`，动画却必须另建子实体 `KnightBladeRig` 挂 `Animator2D`（开启 `SyncSpriteRenderer`）和 `KnightSlashArcFX`，脚本 `KnightController.rs` 还要先 `FindEntityByUniqueName("KnightBladeRig")` 再调 `AnimSetFloat`。 | 设计师无法理解“为什么角色自己已经有 `SpriteRenderer2D`，挂动画还要建一个空子节点”。 |
| **`.aseq` 与角色动画边界不清** | `.aseq`（`MovingBridge.aseq`、`CoinSpin.aseq`、`IntroFlyover.aseq`）是场景属性曲线时间轴，却与角色动画共享同一底部 `Animation Deck` 概念，且内部绑定写死的实体整数 ID（`entity=8`）。 | 新手分不清“平台移动 / 角色帧动画 / UI 动效”到底该新建 `.aseq`、`.anim2d` 还是 `.amob`。 |

---

## 二、 行业标杆横向对标与 AeroStudio 融合策略

| 维度 | **Godot 4** | **Unity 6** | **Spine / Rive** | **AeroStudio 重构融合方案** |
| :--- | :--- | :--- | :--- | :--- |
| **工作区形态** | `SpriteFrames` / `AnimationPlayer` 底部嵌入场景视口 | `Animation` 与 `Animator` 独立停靠窗口 | 独立专用资产工作区（`Setup` vs `Animate` / `Design` vs `Animate` + `State Machine`） | **采用独立资产编辑器标签页（Rive/Spine 模式）**，保留 `Live Backdrop` 真实关卡底图对照，但内部全面吸收 Godot 的渐进式简洁分层。 |
| **2D 帧动画心智** | `AnimatedSprite2D`：左侧 Clip 列表 + 右侧带缩略图的帧网格 + 一键从 SpriteSheet 点选加帧 | `Animation` 窗口支持把多个 Sprite 直接拖入轨道自动排帧 | N/A（主攻骨骼/矢量） | **对标 Godot `SpriteFrames` 增强版**：可视化帧缩略图条 + 内置图集切片选帧器（点击/框选/拖拽成帧），零曲线/零骨骼干扰。 |
| **状态机空间** | `AnimationTree` 独占底部宽画布，节点直接预览 | `Animator` 独立大画布，左侧 Parameters + Layers，右侧 Inspector 调条件 | Rive 底部/独立 State Machine 画布 + Inputs 列表 | **State Machine 升级为编辑器三大主视图之一**，独占中央大画布（左 Parameter/Layer 面板 + 中央节点连线 + 右 Transition 条件检视）。 |
| **动作游戏辅助** | 需配合 `AnimationPlayer` 手动 K `CollisionShape2D` 与 Call Method | Animation Event + 手动 K Collider | Bounding Box 附件 + Event | **帧条下方可折叠紧凑辅助轨**：`Hitbox / Hurtbox`（色块区间条）、`Socket`（挂点关键帧）、`Event`（事件菱形），画布支持框选拖拽直编。 |
| **场景角色组件** | `AnimatedSprite2D` 单节点即完备 | `SpriteRenderer` + `Animator` 同挂主物体 | `Spine/Rive` 专用组件 | **允许破坏性重构场景组件**：支持单实体一体化（合并或同实体直挂，淘汰强制 `KnightBladeRig` 子节点模式）。 |

---

## 三、 对齐后的核心架构边界（Design Decisions Ledger）

通过 `/grill-me` 对话确认，确立以下 **6 项顶层架构决议**：

```mermaid
flowchart TD
    Root["AeroStudio 动画体系边界"] --> CharAnim["角色与 UI 专用动画 (独立编辑器 Tab)"]
    Root --> SceneSeq["关卡过场与机关时间轴 (.aseq Sequencer)"]

    CharAnim --> Anim2D["2D 帧与动作动画 (.anim2d)\n定位: 像素/手绘角色、怪物、道具特效"]
    CharAnim --> Amob["2D 骨骼与矢量动效 (.amob)\n定位: 骨骼蒙皮角色、Rive 交互式 UI 动效"]
    SceneSeq --> SeqUse["场景实体属性曲线 (Transform / Light / Camera)\n定位: 移动浮桥、升降门、过场运镜"]
```

1. **划清「角色动画」与「过场/机关时间轴 (`.aseq`)」两条线**：
   - **`.aseq` 从“2D 动画”心智中剥离**：明确命名为 **「场景过场与机关时间轴（Scene Sequencer）」**，专职驱动场景内多个实体（浮桥、门、灯光、相机）的浮点属性插值曲线；保留其必要性，同时将后续引用从裸 `entity=8` ID 演进为路径/引用槽。
   - **2D 动画专注两类核心资产**：
     - **`.anim2d` — 2D 帧动画（Sprite Frame Animation）**：面向像素/手绘 2D 游戏的主力。
     - **`.amob` — 2D 骨骼与矢量动效（Skeletal & Vector Motion）**：面向骨骼拆件角色与 HUD 矢量交互组件。
2. **工作区模式**：延续 **独立资产编辑器标签页（Rive/Spine 模式）**——双击 `.anim2d` / `.amob` 打开专注编辑器 Tab，通过 `Live Backdrop` 可随时把当前关卡场景透传为底图参考，调完即切回场景。
3. **三大互斥主视图（告别拥挤三栏）**：编辑器标签页顶部提供清晰的模式切换：**`Animate`（帧/动作编辑）｜ `Rig / Setup`（结构/碰撞装配）｜ `State Machine`（状态机）**。
4. **按资产类型智能分型（Type-Specific Chrome）**：打开 `.anim2d` 时**彻底隐藏**骨骼/IK/钢笔/网格/权重/贝塞尔曲线/Spring 面板；打开 `.amob` 时仅在 `Rig / Setup` 模式展示骨骼与蒙皮工具，进入 `Animate` 模式自动收敛为选择与关键帧工具。
5. **`.anim2d` 可视化帧条 + 内置图集选帧器**：核心创作区由「Clip 列表 + 可视化帧缩略图条 + 内置图集切片库」构成；`Hitbox/Hurtbox`、`Socket`、`Event` 作为帧条下方可折叠辅助轨；4/8/32 多方向罗盘仅在 Clip 选择多向模式时渐进显示。
6. **允许破坏性简化场景组件与示例结构**：优化 `SpriteRenderer2D` + `Animator2D` 挂载模型（支持单实体一体化，清理 `CyberKnightHero -> KnightBladeRig` 冗余层级），统一 Texture Slicer 入口并重新对齐 `examples/2d_cyber_knight` 与 E2E 测试。

---

## 四、 编辑器 UI / UX 重设计蓝图

### 4.1 顶层视图结构（3-Mode Architecture）

无论打开 `.anim2d` 还是 `.amob`，顶部标签工具栏保持高度克制与一致：

```text
+---------------------------------------------------------------------------------------------------+
| [← 返回场景]  CyberKnight.anim2d   |  (● Animate)  ( Rig/Setup )  ( State Machine )  |  [Backdrop] [Save] |
+---------------------------------------------------------------------------------------------------+
```

#### 模式 A：`Animate` — 帧与动作编辑视图（设计师 80% 停留界面）

**针对 `.anim2d` 的全新布局（对比旧版三栏彻底减负）：**

```text
+------------------+---------------------------------------------------+----------------------------+
| 左侧: 片段与图集 | 中央: 2D 预览画布 (所见即所得直编)                 | 右侧: 精简上下文检视器      |
|                  |                                                   |                            |
| [Clips 片段] [+] |   顶浮动条: [▶] [⏸] [12 FPS] [Loop ▾] [洋葱皮]    | 只显示当前选中对象 (最多2卡):|
|  ▾ Locomotion    |   (仅多向Clip显示: [🧭 8向罗盘])                   | • 选中帧 -> 切片/时长/Flip  |
|    ● Idle        |                                                   | • 选中Hitbox -> Role/Layer |
|    ○ Run         |            [ 角色精灵实时预览 ]                    | • 选中Socket -> X/Y/Order  |
|  ▾ Combat        |        • 红色虚线框: 可直接拖角调 SwordArc          | • 未选中 -> Clip 基础属性   |
|    ○ Slash       |        • 绿色十字靶: 可直接拖动 slash_fx 挂点       |                            |
|                  |        • 蓝色锚点: 拖放 Pivot 重心                 | (彻底移除9卡轰炸与0..31滑条)|
| ---------------- |                                                   |                            |
| [图集切片库]     |   左下角极简工具: [选择] [调Pivot] [画Hitbox] [放Socket]|                            |
|  [CyberAtlas ▾]  +---------------------------------------------------+----------------------------+
|  [帧0][帧1][帧2] | 底部: 可视化帧缩略图条 (Frame Strip) + 可折叠辅助轨                              |
|  [砍0][砍1][特效]|  帧序: [ 🖼0 (1x) ] [ 🖼1 (2x) ] [ 🖼2 (1x) ] [+ 从图集选帧]   总长: 4帧 / 0.33s |
|  (拖/双击即入帧) |  ▾ 辅助轨 (按需展开):                                                            |
|                  |    Hitbox : |        [████ SwordArc ████]         |  (拖拽起止帧拉长/缩短)      |
|                  |    Socket : |   ◇                      ◇          |  (关键帧位置/显隐)         |
|                  |    Event  : |              ◆ SlashStrike          |  (触发音效/脚本回调)       |
+------------------+---------------------------------------------------+----------------------------+
```

**核心体验升级点：**
1. **所见即缩略图**：帧条里每个格子显示真实裁剪后的精灵缩略图 + 帧序号 + 持续倍率/毫秒（支持左右拖拽调序、拖动右边缘改停留帧数、多选批量改 FPS）。
2. **零手敲切片名**：左侧内置当前绑定的图集切片网格（直接复用 `.import` 切片），支持**双击追加帧 / 拖拽插入帧 / 框选多张图一键生成帧序列**；若图集尚未切片，点击 `[切片图集...]` 直接呼出内置网格/按 Alpha 自动切片浮窗，不再需要跑到主场景外手动切图再找 `"To .amob"`。
3. **渐进式多方向披露**：默认 Clip 为 `Single` 或 `FlipX2Way` 时，界面**完全不出现**方向控制；仅当设计师在 Clip 设置里切到 `4向 / 8向 / 32向` 时，才在画布右上角浮出直观的方向罗盘（点击 `N / NE / E / SE...` 切换方向槽位，而非“Dir 16”数字）。
4. **针对 `.amob` 的 `Animate` 模式减法**：隐藏骨骼创建（`B`）、矢量绘制（`P`）、网格切分（`M`）、权重刷（`W`），只保留「选择/姿态旋转（`V`）」「IK 拖拽（`I`）」，底部是全宽 Dope Sheet，右侧仅在切换到 Curve 视图或选中关键帧时展开紧凑的 Easing 曲线微调抽屉。

---

#### 模式 B：`Rig / Setup` — 结构、骨骼与默认碰撞装配视图

将“一次性结构搭建”与“日常 K 帧/排帧”彻底隔离，避免在调动作时误改骨骼父子关系或默认绑骨：
- **在 `.anim2d` 下**：
  - 展示清晰的 **Actor 基础装配**（默认材质/图集绑定、默认 PPU、默认受击框 `BodyHurtbox`、公共挂点 `Sockets` 如手部/脚底特效点）。
  - 所有操作在中央画布通过 Gizmo 拖拽完成（拖蓝色圆点定 Pivot、拖绿色十字定 Socket 默认位置、拖橙色框定常驻 Hurtbox）。
- **在 `.amob` 下**：
  - 专属开放 **8 大装配工具**（`Bone`、`IK`、`Pen`、`Mesh`、`Weight`、`Physics`、`Slot`、`Hitbox`）与层级树 `Rig Hierarchy`。
  - 工具栏随选择智能分组：做 Rive 矢量 UI 动效时高亮矢量工具；做 2D 骨骼贴图动画时高亮骨骼/网格/权重工具。

---

#### 模式 C：`State Machine` — 独占大画布状态机视图

彻底告别左下角 `240px` 狭小缝隙，升级为行业标准的 **三段式独立状态机工作区**：

```text
+--------------------+-----------------------------------------------+------------------------+
| 左侧: 参数与图层    | 中央: 宽敞状态机节点画布 (完整 100% 高度)      | 右侧: 状态/连线检视器   |
|                    |                                               |                        |
| [Layers 图层] [+]  |    [Entry] ──▶ ┌──────────┐                   | 选中 Transition:       |
|  ● Base (w=1.0)    |                │   Idle   │                   |  Idle ──▶ Run          |
|  ○ UpperBody       |                └────┬─────┘                   |  [ ] Has Exit Time     |
|                    |       SpeedX > 0.2  │▲  SpeedX <= 0.2         |  Blend: 0.08 s         |
| [Parameters 参数]  |                     ▼│                        |  Conditions:       [+] |
|  Float  SpeedX [0] |                ┌──────────┐   Attack          |   • SpeedX  >   0.2    |
|  Trig   Attack [⚡]|                │   Run    │────────┐          |                        |
|  Bool   IsDead [ ] |                └──────────┘        ▼          | (或选中 State 卡片:    |
|                    |                               ┌──────────┐    |  绑定 Clip、Speed、   |
| (运行时可在此直接   |    [Any State] ───────────────▶│  Slash   │    |  一键点击编辑该 Clip)  |
|  拨动滑条/点⚡测试) |                               └──────────┘    |                        |
+--------------------+-----------------------------------------------+------------------------+
```

**核心体验升级点：**
1. **所见即测（Live Sandbox Test）**：状态机模式下右侧或画布角落自带一个小巧的 **Live Preview 小窗**，设计师在左侧直接拖动 `SpeedX` 滑条或点击 `Attack ⚡` 触发器，就能实时看到状态切换连线高亮与角色动作过渡！
2. **自然交互**：双击状态节点直接跳转进入 `Animate` 模式编辑对应 Clip；从节点边缘拖出连线松手到其他节点即建过渡，连线条件默认清晰显示（如 `SpeedX > 0.2`），点击连线在右侧用下拉菜单选择 Parameter + 运算符（不再需要硬点顶部 `+Trans` / `+Cond` 按钮盲猜）。
3. **支持 `Any State` 与 `Entry` 一等公民节点**：对标 Unity Animator，让受击/死亡/攻击等全局抢占状态连线一目了然（底层 `.anim2d` 文本解析已支持 `from="*"` / `AnyState`，只是旧 UI 没有可视化节点）。

---

## 五、 场景组件模型与资产入口一体化重构（打破历史包袱）

基于已确认的**允许破坏性重构场景与资产结构**边界，建议对引擎组件与资源流转做以下正本清源：

### 5.1 合并 `SpriteRenderer2D` 与 `Animator2D`，消灭“傀儡子节点”

- **现状问题**：`NeonRuins.ascene` 中，实体 5 `CyberKnightHero` 挂 `SpriteRenderer2D`，而实体 6 `KnightBladeRig` 只是为了挂 `Animator2D` 而存在的子节点；攻击特效 `KnightSlashArcFX`（实体 7）又需要额外脚本同步坐标与翻转。
- **目标模型（对标 Godot `AnimatedSprite2D` + 挂点自动挂载）**：
  1. **角色主体单实体化**：支持将 `Animator2D` 直接挂载在拥有 `SpriteRenderer2D` 的主实体上，甚至提供合并/升级后的 **`AnimatedSprite2D`** 复合能力（或使 `Animator2D` 自动接管同实体的 `SpriteRenderer2D` 与 `Collider2D`），彻底消除 `KnightBladeRig` 这种纯胶水子节点。
  2. **检视器直达与即时预览**：`Animator2D` 检视器面板顶部提供醒目的 **`[在动画编辑器中打开 ↗]`** 按钮、当前默认状态下拉选择（自动读取 `.anim2d` 内所有 State 名称，无需手填字符串），以及在场景视口直接预览第 0 帧姿势。
  3. **Socket 子节点自动发现**：`KnightSlashArcFX` 挂上 `SocketMount` 后，检视器 `SocketName` 改为下拉选择父实体 `.anim2d` 中定义的 Socket（如 `slash_fx`），引擎自动同步位置、旋转、层级与翻转，无需在 `KnightController.rs` 中手写大量 `SetEntityPosition(this._slashFxId, ...)` 样板代码。

### 5.2 理顺资产入口与 Texture Slicer

```mermaid
flowchart LR
    PNG["角色序列图集 (.png)"] -->|"右键 / 检视器切片"| Slicer["Texture Slicer (.import)"]
    Slicer -->|"一键生成 / 追加 (修正旧文案 To .amob)"| Anim2D["2D 帧动画 (.anim2d)"]
    PNG -->|"直接在 .anim2d 内绑定"| Anim2D
    Anim2D -->|"拖入场景视口 / 实体组件"| Actor["场景 2D 角色实体"]
    Vector["矢量 / 骨骼拆件"] -->|"新建 2D 骨骼/矢量动效"| Amob["Motion (.amob)"]
    Amob -->|"UI 动效 / 骨骼角色"| XamlOrScene["XAML MotionView / 场景实体"]
```

- **清理命名歧义**：
  - `AssetInspectors.rs` 中 `_btnTexToMotion` 文案由误导性的 `"To .amob"` 更正为 **`"生成 2D 帧动画 (.anim2d)"`**（与 C++ `motion_import_atlas_slices` 的真实默认格式保持一致）。
  - 新建菜单（`File -> New` 与 `ContentDrawer` 右键 `Create`）明确语义分组：
    - **2D 帧动画（Sprite Animation `.anim2d`）**
    - **2D 骨骼与矢量动效（Skeletal & Vector Motion `.amob`）**
    - **场景过场与机关时间轴（Scene Sequencer `.aseq`）**
- **右键图集直接创建**：在 Content Drawer 对已切片的 `.png` 右键，直接提供 **`Create 2D Animation from Slices (.anim2d)`**，支持自动按命名前缀（`Idle_0`, `Run_0`）批量分 Clip 创建好 `.anim2d` 并立即打开编辑器。

---

## 六、 分阶段重构施工路线图（Phased Roadmap）

为确保每次改动都可验证、不失控，建议分 **4 个波次（Waves）** 推进落地：

### Phase 1：语义正名、布局解耦与三大主视图框架（架构地基）
- **目标**：先把最刺眼的“杂糅界面”拆干净，建立三视图骨架。
- **主要改动**：
  1. 在 `MotionAndAnimationDeckPane.rs`（建议拆分为 `Anim2DEditorPane.rs`、`MotionRigEditorPane.rs`、`AnimStateMachineCanvas.rs` 三个内聚模块，告别 4745 行巨石文件）实现顶栏三模式互斥切换：`Animate`｜`Rig/Setup`｜`State Machine`。
  2. 为 `.anim2d` 建立专属视图开关：打开 `.anim2d` 时完全屏蔽 8 个 Rive 骨骼工具、`224px` 曲线/Spring 面板与 `Dir 16` 按钮（仅当当前 Clip `dirMode != Single && dirMode != FlipX2Way` 时显示方向罗盘）。
  3. 修正 `AssetInspectors.rs`（`"To .amob"` -> `"To .anim2d"`）及全局新建菜单的中英文术语对齐。
- **验收标准**：打开 `.anim2d` 时界面清爽度立竿见影，State Machine 拥有完整中央大画布且支持缩放/平移/`Any State` 节点显示。

### Phase 2：`.anim2d` 可视化帧条 + 内置图集选帧器（设计师核心生产力）
- **目标**：彻底消灭“手敲切片名”和“纯文本帧条”，达到 Godot `SpriteFrames` 级别的直觉体验。
- **主要改动**：
  1. C++ 后端（`Anim2DAuthoringBridge.cpp` / `SessionAuthors.cpp`）向 UI 暴露切片纹理 UV 矩形与已绑定图集的所有切片元数据（`HostPublishAnim2dAtlasSlices`）。
  2. UI 侧在 `Animate` 左侧构建 **Clip 分组列表 + 图集切片库面板**，支持点击/拖拽/框选切片直接生成帧或插入指定帧位置。
  3. 重做底部时间轴为 **真实精灵缩略图 Frame Strip**（支持拖拽重排、帧倍率/时长调整、洋葱皮前/后帧对比），并在下方提供可折叠的 **Hitbox / Socket / Event 紧凑辅助轨**。
  4. 右侧 Inspector 收敛为上下文单卡/双卡模式（只显示当前选中的 Frame / Hitbox / Socket / Clip），移除 9 卡常驻堆叠。

### Phase 3：State Machine 交互闭环 & `.amob` 工具分流
- **目标**：打通状态机所见即所得调试体验，同时理顺 `.amob` 的设计/动画分层。
- **主要改动**：
  1. 完善 `State Machine` 模式的三栏交互：左侧 Parameters（支持拖拽排序、测试时直接点 Trigger/拖 Float 数值）+ Layers；中央画布支持节点拖出拉线建 Transition、右键设 Default State、画布角落嵌入实时动作预览小窗；右侧显示 Transition 混合时长、Exit Time 与条件组合列表。
  2. 对 `.amob` 实现 `Rig/Setup` vs `Animate` 工具隔离：8 个装配工具仅在 `Rig/Setup` 激活；`Animate` 模式收敛为 Pose 选择 + IK + Dope Sheet + 按需展开的 Curve 抽屉。

### Phase 4：场景组件一体化重构与 `2d_cyber_knight` / E2E 重对齐
- **目标**：从“场景角色挂载”到“导出运行”全链路焕新并回归绿灯。
- **主要改动**：
  1. 优化 `SchemaDocumentHost.cpp` 与 `AeroEngine` 运行时：支持 `Animator2D` 直接挂载于 `SpriteRenderer2D` 主实体并自动接管精灵/翻转/碰撞盒同步；`Animator2D` 与 `SocketMount` 检视器支持下拉选择 `.anim2d` 状态名与 Socket 名。
  2. 重构 `examples/2d_cyber_knight`：将 `KnightBladeRig` 合并回 `CyberKnightHero` 主实体，精简 `KnightController.rs` 中冗余的手工子节点同步逻辑，补充更丰富的多帧跑跳/挥砍示例动画。
  3. 同步更新 `tests/unified_workbench_e2e/specs/studio_2d_showcase/S2D-02_artist_slicer_material_and_motion.e2e.json` 及相关 CTest 用例，确保 `AeroEngine` + `AeroStudio` 全量测试门禁 100% 通过。
