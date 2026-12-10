# AeroStudio 2D 动画与角色系统重构架构蓝图（v4 极简一体化定稿）

> **文档状态**：定稿（经架构圆桌审计 + 4 项核心拍板 + UI 融合渲染确认）  
> **UI 视觉参考**：`docs/anim2d-workbench-v4-concept.jpg`  
> **核心定位**：`Anim2D` 与 `UnifiedMotionRuntime`（`.amob` 矢量/骨骼 UI 动效）**保持独立**；彻底删除 Gen 1 / Gen 1.5 旧模型与每帧字符串解析的场景 Godot 动画节点，**不背历史迁移包袱**；以**「单周期时间轴 + 顶部方向罗盘 + 4 大类自由轨道 + 根节点收口右侧 Inspector + 动画/装备/皮肤/状态机/脚本一体化 `.anim2d`」**构建零冗余、零分配、确定性的游戏 2D 动画引擎与原生融合设计器。

---

## 一、 核心架构决议（v4 Design Decisions Ledger）

### 决议 1：`Anim2D` 与 `Motion (.amob)` 保持独立，彻底清除旧运行时
- **引擎侧保持清晰边界**：
  - **`Anim2DRuntime`（`.anim2d`）**：专职游戏 2D 角色/单位一体化动画（精灵帧多轨、1~32 向朝向、换肤/挂点装备、战斗碰撞框/窗口、多层状态机、控制脚本）。
  - **`UnifiedMotionRuntime`（`.amob`）**：专职矢量/骨骼/UI 动效（Rive 风格）。
  - **`SequencerPlayer`（`.aseq`）**：专职跨实体关卡过场演出。
- **直接删除（不做迁移）**：
  - 删除引擎内每帧字符串解析的 `AnimatedSprite2D` / `AnimationPlayer` / `AnimationTree` 场景动画运行时（`SceneAnimationSpecs.hpp`、`StepGodot2DAnimationNodes` 等重复管线）；
  - 删除 `.anim2d` 内部的 Gen 1 遗留结构（`clip.frames`、`bodyKeyframes`、`clip.overlays`、`clip.sockets`、`defaultSockets`、`clip.colliders`、`defaultColliders`）与 Gen 1.5 遗留结构（`asset.parts`、`clip.partTracks`、`dirAnchors`、`spriteFrames`）；
  - 删除原 v3 草案中的水平展开 `dirMarkers` 与 `per_segment` 冗余机制。

### 决议 2：单周期时间轴 + 顶部方向罗盘（极简多方向模型）
- **铁律**：无论动画是 `Single`（1 向）、`FlipX2Way`（2 向）、`Way4`、`Way8`、`Way17FlipX` 还是 `Way32`，**每个 Animation 的时间轴永远只有 1 个动作周期（例如 `0.00s ~ 0.32s`，4 帧）**，绝不水平拉长 17/32 倍。
- **方向切换交互**：
  - 单向/横版动画隐藏方向罗盘，零额外心智；
  - 多方向动画在舞台顶栏显示极简方向罗盘 `[◀] Dir 04 (45°) [▶] [⟳ Turntable]`；
  - **切换方向时，底部时间轴行数、时间标尺、帧格长度原地锁死不动**，仅原地刷新：
    1. **多方向视觉轨**（如 `Body`、`Armor`）：帧格缩略图热切换为新方向对应切片（支持 `pattern` 模板批量映射与逐方向手工拖图/局部偏移覆写 `●`）；
    2. **挂点跟随视觉轨**（如 `SlashFX @hand_r`）：时间轴缩略图不变，画布随挂点自动移动到新朝向位置；
    3. **全向挂载轨**（如 `hurtbox · All Dirs`）：不动；
    4. **分方向挂载轨**（如 `hand_r`、`hitbox_slash · By Dir`）：时间条不动，轨道头徽章实时显示 `◆ Key (Dir XX)`（关键方向）或 `◇ Auto`（3~5 个关键方向自动线性/角度插值，画布一拖自动转正为 `◆ Key`）；
    5. **音频 / 事件与战斗窗口轨**：天然全方向共享，完全不动。
  - **镜像半圆（`Way17FlipX` 的 `Dir 17..31`）**：画布与视觉缩略图实时水平镜像预览，显示 `↔ Mirror of Dir (32-d)`，拖动自动反向映射回源方向。

### 决议 3：`.anim2d` 升格为「2D 角色一体化资产（Actor2D）」
- 不再拆出 `.prefab` / `.animator` / `.skin` / `.hitbox` 碎片文件，**1 个 2D 角色/单位 = 1 个 `.anim2d` + 1 个 `.rs` 脚本**。
- **运行时真绑定**：关卡 `.ascene` 中实体挂载 `Animator2D(controllerPath="anims/CyberKnight.anim2d")` 时，`EngineWorld` 自动加载动画、按需初始化默认物理体、并**自动挂载 `.anim2d` 声明的 `script="scripts/CyberKnight.rs"`**（关卡实例可在组件上做 `Skin` / `Equip` / `Script` 覆写）。
- **装备与换肤融合**：
  - **同帧换装/换皮**：每条 `visual` 轨可绑定逻辑槽位 `slot`（如 `body`、`armor`、`cargo`），通过 `.anim2d` 内的 `skin` 映射表或运行时 `AnimSetSkin` / `AnimSetSlotTexture` / `AnimSetTrackVisible` 瞬间切换；
  - **独立挂件装备**：在 `mount kind=AnchorPoint`（如 `hand_r`、`back`、`muzzle`）上直接配置 `default_equip`（贴图切片或子 `.anim2d`），画布实时预览，运行时通过 `AnimEquipAtSocket` 热替换。
- **PPU 单一真源**：精灵尺寸默认由 `<texture>.png.import` 的切片像素尺寸 ÷ `.import` PPU 自动推导，`.anim2d` 仅在显式缩放时覆写 `w/h`。

### 决议 4：原生 AeroStudio 5 区工作台（左树去设置 + 根节点 + 全属性进右侧 Inspector）
- **视觉体系**：100% 融合 AeroStudio 现有 UE5.5 + JetBrains 冷炭灰主题（`#0F1013` / `#131519` / `#1A1C20` / `#212429` + 钴蓝 `#3574F0`）与三区顶栏、原生停靠标签页、红绿 X/Y 数值徽章及底部状态栏。
- **左侧停靠栏（严禁放置任何设置控件）**：
  - 上半 **`Animation` 标签页**：顶部标题栏仅保留 `+`（新建动画）、`SM`（切换状态机）、`RS`（打开脚本）；内部为极简 2 级树：
    - **可选中根节点**：`▾ ◆ CyberKnight [Actor2D]`（点击后在右侧 `Inspector` 编辑 Actor 全部总属性：名称、脚本、默认状态、默认 FPS、YSort、地面物理盒 `body_box`、材质槽位 `slot`、皮肤预设 `skin`、默认装备 `equip`）；
    - **子节点（Animation 列表）**：`Idle`、`Run`、`Jump`、`Slash`、`Carry`、`Hurt`、`Die`（支持复制动画、重命名、删除）。
  - 下半 **`Project` 标签页**：常驻项目资产树（点击 `.png` 刷新右侧 `Atlas Slices`，拖 `.wav` 进音频轨，拖 `.rs` 绑脚本）。
- **中央舞台（`Document Stage`）**：
  - 原生文档标签页；顶部浮条含播放控制、`Onion`（当前方向周期内回绕、全可见视觉轨）、`Mirror ↔`、以及仅多方向动画显示的 `Dir XX · Turntable` 罗盘；
  - **画布直编**：统一 `ComputeAnim2dStageFit()` 坐标变换（按 Actor/Clip 最大包围盒稳定定帧，消除镜头呼吸抽搐），支持画布直接拖拽/四角缩放/旋转 `Mount`（`Hitbox`/`Hurtbox`/`Trigger`/`AnchorPoint`）与 `Visual` 帧偏移/Pivot，严格遵守轨道 `locked`/`visible`。
- **底部停靠栏（`Animation | Console | Profiler | Debugger`）**：
  - 4 大固定分组，每组内 `0..N` 条轨道**完全自由添加/复制/跨动画粘贴**：
    1. `VISUAL [+]`：所有视觉轨平等渲染逐帧缩略图卡片，支持拖拽排序与拉边改时长（合并单步 Undo）；
    2. `MOUNT [+]`：`Hitbox` / `Hurtbox` / `Trigger` / `AnchorPoint`；
    3. `AUDIO [+]`：带缓存 WAV 波形的音效轨；
    4. `EVENT & WINDOW [+]`：脚本事件回调 + 战斗窗口（`Cancel` / `Invuln` / `Armor` / `Counter`）。
- **右侧停靠栏**：
  - 上半 **`Inspector`**：严格上下文单卡——选中根节点看 Actor 总属性（含 Skins / Equips / Slots / Script / BodyBox），选中动画看 Animation 定义，选中轨道/帧/挂载/音频/事件/窗口看对应单卡；
  - 下半 **`Atlas Slices`**：自动回显 `.import` 的 `PPU` 与网格 `C×R`，提供 `[Auto Pattern]` 一键生成多方向/多帧切片映射。

---

## 二、 `.anim2d` v3 极简规范文本格式

```ini
@aero-anim2d version=3

# 1. 角色一体化头（运行时自动挂载脚本与默认物理盒）
actor name="CyberKnight" script="scripts/CyberKnight.rs" default_state="Idle" fps=12 ysort=false body_box=0.35,0.55

# 2. 材质/外观槽位、皮肤预设与默认挂点装备（尺寸默认走 .import PPU）
slot name="body"  tex="textures/CyberAtlas.png" lit2d=true blend=Alpha
slot name="armor" tex="textures/CyberAtlas.png" lit2d=true blend=Alpha
slot name="vfx"   tex="textures/SlashFX.png"    lit2d=false blend=Additive
skin name="NeonBlue"  armor="textures/CyberAtlas.png"
skin name="GoldArmor" armor="textures/CyberAtlas_Gold.png"
equip mount="hand_r" asset="weapons/PlasmaBlade.anim2d"

# 3. 动作 Animation：永远只有 1 个周期！
anim name="Slash" dir_mode=FlipX2Way loop=OneShot fps=12
  # 视觉层（所有视觉轨平等；支持显式 frames 列表 或 pattern 模板 + 稀疏方向覆写）
  visual name="Body"    slot="body"  order=0 frames="knight_slash_0:0.08,knight_slash_1:0.08,knight_slash_2:0.08,knight_slash_3:0.08"
  visual name="Armor"   slot="armor" order=1 pattern="armor_slash_{frame}"
  visual name="SlashFX" slot="vfx"   order=4 attach="hand_r" blend=Additive frames="slash_0:0.08,slash_1:0.08,slash_2:0.08,slash_3:0.08"

  # 挂载层（全向共享 或 by_dir 关键方向自动插值）
  mount name="hurtbox"      kind=Hurtbox     shape=Aabb hw=0.35 hh=0.55
  mount name="hand_r"       kind=AnchorPoint by_dir=true key dir=0 x=0.32 y=0.05 rot=0
  mount name="hitbox_slash" kind=Hitbox      shape=Obb  attach="hand_r" x=0.85 y=0.10 hw=0.70 hh=0.45 rot=18 start=0.08 end=0.24 damage_tag="LightSlash" hit_group=1 hitstop=3

  # 音频 / 事件 / 战斗窗口层（天然全方向共享）
  audio  time=0.08 clip="audio/Slash.wav" vol=0.90
  event  time=0.08 name="OnSlashStrike" call="OnSlashStrike" int=1 str="light"
  window name="CancelDash" kind=Cancel tag="Dash,Jump" start=0.16 end=0.32

# 4. 多层状态机（支持 track_mask 上下身分层）
param name="Speed" kind=Float default=0
param name="Attack" kind=Trigger default=0
layer name="Base" entry="Idle" blend=Override weight=1.0
  state name="Idle"  anim="Idle"  pos=100,120
  state name="Run"   anim="Run"   pos=320,120
  state name="Slash" anim="Slash" pos=320,280
  transition from="Idle"  to="Run"   when="Speed > 0.1"
  transition from="Run"   to="Idle"  when="Speed <= 0.1"
  transition from="*"     to="Slash" when="Attack fired"
  transition from="Slash" to="Idle"  exit_time=1.0
```

---

## 三、 双仓重构施工路线图

### Phase 1：AeroEngine 底座净化与升级
1. **删除冗余旧管线**：移除 `SceneAnimationSpecs.hpp`、`StepGodot2DAnimationNodes` 及相关重复组件/脚本绑定；清零 `Anim2DAsset` / `Anim2DRuntime` 中的 Gen 1/1.5/dirMarker 遗留字段与分支。
2. **实装 v3 极简运行时**：
   - 单周期 `Anim2DAnimationDef`（`visualTracks` + `pattern` + 稀疏 `dirOverrides`、`mounts` + `attach` + `byDir` 关键方向自动插值、`audios`、`events`、`windows`）、`slots` / `skins` / `equips`、`bodyBox`、`layer.trackMask`；
   - **修复核心语义与性能缺陷**：`version=3` 严格读写、`Loop + hasExitTime` 先判跃迁再回绕、`PingPong` 事件区间、`Trigger` 碰撞派发、`EngineWorld` 调整为 **脚本 → 动画 → 挂点/碰撞派发 → LateUpdate** 消除 1 帧延迟、`AttachEntityAnimator2D` 真挂载 `controllerScript`、排序后的确定性事件/碰撞派发、`CaptureState`/`RestoreState` 快照、脏标记延迟求值 + 预分配 Pose 复用缓冲；
   - **渲染保真与合批**：`SpriteBatch2D` / `LightRhi` / `WorldRenderer` 接入 `RhiBlendMode`（`Alpha` / `Additive` / `Multiply`），修正 `pickId` 不再打断 2D 精灵合批。

### Phase 2：AeroStudio 设计器解耦与 v4 原生融合
1. **控制器与桥接重构**：清理 `Anim2DAuthoringBridge.cpp` 中 Era 1/2 死代码与 `10000+idx` 魔数，补齐 `Anim2dPatchTransitionCondition`、关键帧重排、带 `mergeKey` 的单步拖动 Undo、WAV 波形 `(path, mtime)` 缓存，并将 `ProjectValidator.cpp` 升级为直接调用 `Anim2DControllerAsset::ParseFromText()` 校验全字段与 `.import` 切片存在性。
2. **舞台画布统一与直编**：抽取唯一 `ComputeAnim2dStageFit()`（按 Clip/Actor 最大包围盒锁定，消除镜头呼吸抽搐并 100% 对齐拾取坐标）；实现 `VisualTrack` 与 `Mount`（移动/四角缩放/旋转/挂点）画布直编；修复单周期全可见视觉轨洋葱皮与 `Additive` 混合预览。
3. **原生融合 UI**：
   - 左侧停靠栏更名 `Animation`，去设置，新增可选中根节点 `Actor2D`；
   - 中央舞台接入条件式方向罗盘 + `Turntable`；
   - 底部单周期 4 大层时间轴（所有视觉轨平等显示帧格，切方向原地热刷新缩略图与 `◆ Key / ◇ Auto` 徽章）；
   - 右侧严格上下文单卡 `Inspector`（根节点总属性含 Skins/Equips/Slots/Script/BodyBox）+ `Atlas Slices`（`.import` 回显 + `[Auto Pattern]`）。

### Phase 3：样板净化与双仓全量回归
- 将 `examples/2d_cyber_knight/anims/CyberKnight.anim2d` 及测试夹具升级为纯净 v4 格式，清除 `NeonRuins.ascene` 与 `CyberKnight.rs` 中的重复定义；
- 全量通过 `AeroEngine` CTest（`/GR-` Zero-RTTI）与 `AeroStudio` CTest + Unified Workbench E2E。

---

## 四、 `@aero-anim2d version=4` 专业级演进闭环（已完成）

1. **AeroEngine 零分配与专业战斗/状态机内核**：
   - 彻底修复镜像挂点旋转（`-deg` 替代 `180-deg`）、音频尾音拉伸剪辑时长、HitGroup 同攻击周期去重 + 自动双方 Hitstop + 3 参伤害回调 + 独立 `OnAnimTriggerEnter`/`OnAnimTriggerExit` + AABB 粗筛、`AttachEntityAnimator2D` 自动补全 `body_box` 物理盒、Trigger 输入缓冲 TTL（`buffer_sec`）、`PingPong` 完整周期与 `t=0` 首帧事件、`byDir + keyframes/curves` 叠加求值、`RebuildLookup` 零状态污染、子 `.anim2d` 装备全视觉轨渲染。
   - 新增 `Anim2DIdleState::Sleeping` 休眠跳帧、真脏标记延迟求值、`RebuildLookup()` 预编译 `slicePattern`（运行时零字符串分配）、`WorldRenderer` 哈希纹理缓存、逐通道三次贝塞尔曲线（Transform / Opacity / TintRGB / Emissive / Audio / RootMotion）、Root Motion 增量提取、Skin Tint（`#RRGGBBAA`）、状态机 `BlendSpace1D` / `SubStateMachine` / 过渡 `fade`/`priority`/`interruptSource`/`window(Kind,Tag)` 与运行时 `SetLayerWeight`。
2. **AeroStudio 解耦与专业级工作台**：
   - 新增独立 `Anim2DV4AuthoringService`（`Anim2DAuthoringController.hpp/.cpp`）与模块化 `ui/shell/Anim2DV4ProToolsPane.rs`；统一单源 Inspector；补全 Live Backdrop、棋盘格/1m 网格/地面基准线、多帧洋葱皮、Root Motion 轨迹与 Tint/Emissive WYSIWYG 预览、工具栏模式与栅格吸附、单步合并画布拖拽 Undo、音频实时试听、`{dir}+{frame}` 智能切片模板识别与 `ProjectValidator` 深度资产校验。
