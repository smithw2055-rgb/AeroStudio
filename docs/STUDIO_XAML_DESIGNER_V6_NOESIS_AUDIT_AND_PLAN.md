# AeroStudio XAML Designer 6.0 审查与演进蓝图（对标 NoesisGUI v4.0.1 / Noesis Studio）

- **审查基线**：AeroStudio 当前工作树全栈实现（已覆盖旧版 [STUDIO_XAML_DESIGNER_AUDIT_AND_PLAN.md](file:///c:/Projects/AeroStudio/docs/STUDIO_XAML_DESIGNER_AUDIT_AND_PLAN.md) 中大部分 Wave 1–4 能力，累计注册 78 条 `xaml_*` 命令）
- **对标基准**：[NoesisGUI v4.0.1 Documentation Index](https://www.noesisengine.com/docs/Gui.Core.Index.html) 与 **Noesis Studio** 官方工作流（Canvas/Toolbox、Navigator、Properties、Interactivity/Behaviors、Animation Timeline、Working With Data、Resources & Themes、Paths & Shaders、3D Transforms、Inspector 性能诊断与 Hot Reload、Localization & BiDi）
- **核心审查范围**：
  - UI 层：[CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs)、[XamlInspectorPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlInspectorPane.rs)、[XamlHierarchyAndStatesPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlHierarchyAndStatesPane.rs)、[ConsoleProfilerDebuggerPane.rs](file:///c:/Projects/AeroStudio/ui/shell/ConsoleProfilerDebuggerPane.rs)
  - 编辑器核心与命令层：[SessionCommandsXaml.cpp](file:///c:/Projects/AeroStudio/src/editor/bindings/SessionCommandsXaml.cpp)、[XamlDesignerController.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/editors/XamlDesignerController.hpp)、[XamlDesignerController.cpp](file:///c:/Projects/AeroStudio/src/editor/editors/XamlDesignerController.cpp)、[XamlVsmAndStoryboardCodec.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/editors/XamlVsmAndStoryboardCodec.hpp)、[XamlVsmAndStoryboardCodec.cpp](file:///c:/Projects/AeroStudio/src/editor/editors/XamlVsmAndStoryboardCodec.cpp)、[XamlTemplateAndResourceService.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/editors/XamlTemplateAndResourceService.hpp)、[XamlDesignDataSynthesizer.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/editors/XamlDesignDataSynthesizer.hpp)、[XamlLanguageService.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/editors/XamlLanguageService.hpp)
- **演进定位**：**取长补短**——固化 AeroStudio 独有的“引擎原生一体 + 源码双栏 + RealScript 穿透 + `<MotionView>` 矢量动效下钻”护城河；同时消除当前实现中的**浅层/半成品操作隐患**，系统吸收 NoesisGUI / Noesis Studio 在**矢量绘制、Behaviors 交互架构、数据驱动建模、UI 渲染诊断视图（Overdraw/Batches/Wireframe）及本地化/RTL 生产闭环**上的成熟经验。

---

## 一、 基线盘点：V5 蓝图落地现状与遗留边界

相比旧版 V5 审查文档，当前工作树已落地了大量基础与中高阶功能，但部分功能停留在“有骨架/有可视化、缺深交互或存在边界缺陷”的状态：

| 领域 | 当前工作树已实装能力 | 仍存在的核心断层 / 浅层实现 |
| :--- | :--- | :--- |
| **设计期隔离与诚实语义** | `d:IsHidden` / `d:IsLocked` 无损持久化、诚实空时间轴、Property Peg 6 态溯源 | 基本达标，需补充运行时与设计态联合探针 |
| **画布操纵与布局** | 悬停渐进线框、四边可点 Margin 锚点钉、Grid 轨道尺、`Transform Tool (E)`、画板边缘拖拽缩放、Style Dropper (`K`) | 缺 `Alt+拖拽` 克隆、横竖屏一键反转、Safe Area 导轨、画布内 Gradient 操纵工具；`Z` 键直接复用为 Pan |
| **矢量路径与 9-Slice** | `Path` 顶点拖拽初版、9-Slice 橙色参考线绘制 | **实测缺陷**：Path 解析仅认 `M/L/Z` 会破坏含 `H/V/C/Q/A` 的路径；9-Slice 导轨仅绘制不可拖；`Rectangle/Ellipse/Line` 以 `<Border>` 冒充 |
| **VSM / Triggers / 时间轴** | `Base` 基态、正交 VSM 分组折叠、3 种 Trigger Action、可收起曲线抽屉 | **实测缺陷**：`Ctrl+滚轮` 错改动画总时长；缺多关键帧框选/复制/分组/逐帧缓动；缺 `EventTrigger`、`Behaviors` 与 VSM `From→To` 过渡 |
| **模板 / 组件 / 资源 / 数据** | `ControlTemplate` + `DataTemplate` + `ItemsPanel`、`Make Into UserControl`、Design Tokens 颜色原地编辑（Local）、Theme 切换、Sample Data JSON 预设 | 缺 `UserControl` 对外暴露 `DependencyProperty`；资源不支持拖拽赋值与外部字典编辑；缺无代码 Data Structures / 集合条目编辑器 |
| **特效 / 3D / 游戏 UI 诊断** | `Effect` 5 项枚举预设、`ClipToBounds`、2D Transform + 9 点枢轴 | `Effect` 非标准对象树，缺 `DropShadowEffect/BlurEffect/ShaderEffect` 参数化、几何 `Clip/OpacityMask`、`3D PlaneProjection`、UI Overdraw/Batches/Wireframe 诊断视图及 Locale/RTL 预览 |

---

## 二、 扬长：AeroStudio 的 5 大差异化优势（Keep & Amplify）

以下能力是 AeroStudio 相对 Noesis Studio（独立编辑 + 引擎插件模式）的天然优势，在 6.0 演进中不仅不能削弱，还应进一步与新能力联动：

1. **引擎内生 Live 3D/2D 场景底图叠合（Live Scene Backdrop）**
   - 直接在真实渲染画面之上排布 HUD（`xaml_toggle_live_backdrop`）并原生支持 `viewport://scene_main` 3D `RenderTargetView` 嵌入控件（[XamlDesignerController.cpp](file:///c:/Projects/AeroStudio/src/editor/editors/XamlDesignerController.cpp#L2953)），彻底消除外部独立 UI 工具“盲调配色与可读性”的痛点。
2. **源码 ⇄ 画布双栏无损编辑 + RealScript 跨语言穿透**
   - 原生提供 `Canvas / Split / XAML / Split .rs` 四模式、保留注释与格式的无损增量 DOM 补丁、`F12` 跨语言跳转资源/事件函数（[XamlLanguageService.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/editors/XamlLanguageService.hpp#L123-L147)）以及 ViewModel 成员自动反射，无需像 Noesis 工作流那样在 Studio 与 VS Code 之间频繁切屏。
3. **Blend 级值溯源（6 态 Property Peg）与 `PART_*` 契约守护**
   - [XamlDesignerController.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/editors/XamlDesignerController.hpp#L140-L147) 完整建模 `Default / Local / Resource / Binding / TemplateBinding / Animated` 六态来源，并配合 `ControlTemplate` 的 `PART_*` 契约校验与一键补全（`xaml_fix_missing_template_part`），工程可控性极强。
4. **XAML 布局 + `<MotionView>` 矢量动效一体化下钻**
   - 画布双击 `<MotionView>` 直接通过面包屑下钻编辑 `.amob` 矢量动效资源（[CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L5236-L5244)），实现“结构化 UI 布局 + Rive 级状态机矢量动效”同工作台闭环。
5. **高密度单手画布微交互**
   - 已内置 `Style Dropper (K)` 跨控件格式刷、选中框四边可点 Anchor Pin 锁链钉、Grid 轨道尺及录制态自动改写 `RenderTransform` 的防重排保护。

---

## 三、 全维度横向对标矩阵（NoesisGUI v4.0.1 / Studio vs AeroStudio）

| 对标维度 | NoesisGUI v4.0.1 / Noesis Studio 标杆 | AeroStudio 当前源码实况 | 综合研判 |
| :--- | :--- | :--- | :--- |
| **画布、视口与快捷键** | `V/A/P/H/Z` 完整工具集、`Alt+Drag` 复制、`Ctrl+'` 开关装饰器、Stage 顶栏横竖屏切换 | 已有 `V/A/E/H/I/K` 与 Artboard 边缘拖放；缺 `Alt+Drag` 克隆、横竖屏一键反转、Safe Area 与独立 `Z` 框选放大 | **有骨架，缺细节肌肉记忆** |
| **矢量 Path 与 Shape** | 自由钢笔绘制贝塞尔、节点/控制柄编辑、复合路径与布尔运算；真 `<Rectangle/Ellipse/Path>` | `P` 仅 2 个模板；`A` 编辑 `Path` 仅支持 `M/L/Z` 整数点并会损坏 `H/V/C/Q/A`；基础图形用 `<Border>` 冒充 | **P0 缺陷 + 核心短板** |
| **9-Slice 与 Gradient** | 独立 `Gradient Tool` 画布拉起止点/半径/色标；完整模板/边框拉伸体系 | 9-Slice 仅画 4 条橙线不可拖动；Gradient 仅在右侧 Inspector 调参数 | **半成品需补齐闭环** |
| **Interactivity 交互** | Visual States + `Event/Data/Property/Key/Timer` Triggers + Conditions + Actions + **Behaviors 架构** | 仅 `<Trigger>/<DataTrigger>` + 3 种 Action；无 `EventTrigger`、无 `Behaviors`、无 `InvokeCommand/ChangeProperty` | **P1 核心能力断层** |
| **VSM 状态机与过渡** | 分组状态 + `DefaultTransition` + 任意 `From → To` 状态对时长/缓动/自定义过渡 Storyboard | 已有 `Base` 与正交分组预览；但仅支持单向 `<VisualTransition To="..."/>`，无 `From→To` 与过渡缓动 | **P1 体验落差** |
| **动画时间轴与曲线** | 独立视口缩放/平移、多关键帧框选/批量操作/复制粘贴、按元素分组轨道、**逐关键帧缓动** | `Ctrl+滚轮` 错改动画总时长；仅单关键帧拖拽；无框选/复制/分组；缓动挂在整条轨道而非单帧段 | **P0 操作隐患 + P1 深度不足** |
| **Working With Data** | 独立 Data Panel：**Data Structures** 建模 + 多套 **Data Sets** + 字段拖拽上画布生成绑定控件 | 已有 Sample Data JSON 预设与单字段覆写；强依赖既有 `.rs`/JSON，缺无代码结构/集合编辑器与拖放生成 | **P1/P2 设计师前置协作短板** |
| **组件与模板复用** | ControlTemplate / DataTemplate / ItemsPanel + 可参数化复用 Component | 三大模板与 `Make Into UserControl` 均已打通；缺组件对外暴露 `DependencyProperty` 向导 | **差临门一脚** |
| **Resources & Themes** | 面板内新建/搜索/删除/全局编辑、`MergedDictionaries` 编排、直接拖到画布赋值 | 仅 `Local` 纯色可原地调色；外部字典/渐变不可原地改；不支持拖拽赋值；无搜索/新建/合并字典管理 | **P1 规模化短板** |
| **Effects / Shaders / 3D** | `<UIElement.Effect>`（DropShadow/Blur/自定义 **ShaderEffect**）、Shader Brush、几何 Clip、**3D Transforms** | `Effect` 仅为 5 项枚举字符串；仅 `ClipToBounds` 布尔开关；仅 2D `RenderTransform` | **P2 视觉天花板受限** |
| **诊断、热重载与本地化** | **Noesis Inspector**（`Wireframe / Batches / Overdraw / PPAA / Stats` + Live Visual Tree）、保状态热重载、`LocExtension` + **BiDi/RTL** | 缺 UI 渲染诊断覆盖层与 Play 态 Live Visual Tree；顶栏有 Theme 但缺 `[Locale ▾]` 与 `[RTL]` 实时预览；缺手柄焦点连线图 | **P1 生产级杀手锏缺口** |

---

## 四、 全量源码级缺陷与能力缺口台账（共 22 项）

> [!IMPORTANT]
> 本台账基于当前工作树源码逐项核验，分为 **7 大子域（`XAML6-*`）**，明确区分「已有功能缺陷/半成品修复」与「对标 Noesis 吸收的新增核心能力」。

### 4.1 域一：画布操纵、矢量 Path、9-Slice 与基础控件完整性（`XAML6-CANVAS`）

| 编号 | 优先级 | 性质 | 源码精确定位 | 现状实测问题 / 差距 | 目标设计规范（对标 Noesis Studio） |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **XAML6-CANVAS-01** | **P0** | 缺陷修复 | [CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L4192-L4221) | `RebuildSelectedPathVerticesCache()` 仅剥离 `M/L/Z` 并用空格切 `x,y`，`SerializeSelectedPathVerticesData()` 强行以 `M/L` 整数重写：编辑含 `H/V/C/Q/A` 的 `<Path>`（含内置 `PathChamfer`）会直接丢点并破坏几何。 | 升级为完整 SVG/XAML Mini-Language 几何解析与无损回写（支持 `M/L/H/V/C/Q/S/T/A/Z` 及相对指令）；`Direct Selection (A)` 区分锚点与三次/二次贝塞尔控制柄，支持加点、删点、角点/平滑点切换。 |
| **XAML6-CANVAS-02** | **P0** | 半成品补完 | [CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L6571-L6586)<br>[CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L5151-L5166) | 9-Slice 橙色四边切片线只在 `Render` 阶段绘制，未接入鼠标命中检测与拖拽逻辑，无法直接在画布调整 `NineSlice`。 | 在 `OnXamlAdornerMouseDown/Move/Up` 增加 4 条切片线的命中光标（`SizeWE/SizeNS`）与实时拖拽反馈，拖拽结束原子提交 `NineSlice="L,T,R,B"`（带实时像素气泡提示与边界防交叉钳位）。 |
| **XAML6-CANVAS-03** | **P0** | 缺陷修复 / 语义补齐 | [XamlDesignerController.cpp](file:///c:/Projects/AeroStudio/src/editor/editors/XamlDesignerController.cpp#L2934-L2960) | Palette 中 `Rectangle / Ellipse / Line` 生成的都是 `<Border>`；且缺失 `ItemsControl / ListBox / ComboBox / TabControl / RadioButton / ToggleButton / Expander / Viewbox / UniformGrid` 常用控件模板。 | 1. 矢量图形改发真实 `<Rectangle>` / `<Ellipse>` / `<Line>`（或对应真 Shape 标签）以支持 `Fill / Stroke / StrokeThickness / StrokeDashArray`；<br>2. 扩充内置 Palette 至完整游戏 UI 控件谱系（含 `NineSliceImage`、集合与导航容器）。 |
| **XAML6-CANVAS-04** | **P0** | 交互手感 | [CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L2407-L2421)<br>[CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L3012-L3050) | 1. 缺少 `Alt + 拖拽` 原地复制元素；<br>2. 顶栏分辨率预设仅硬编码 4 个横屏尺寸，缺一键横竖屏反转（Portrait/Landscape）；<br>3. 快捷键 `Z` 直接映射为 `pan`，无独立缩放工具；缺 `Ctrl+'` 装饰器快速显隐。 | 1. 选中元素拖拽时按住 `Alt` 触发零跳变就地克隆拖拽（光标显示 `+` 副本微标）；<br>2. 分辨率胶囊旁增设 `[⇄ 旋转横竖屏]` 与移动端/主机/超宽屏预设（`21:9`、`16:9`、`9:16`、`16:10`）；<br>3. 新增 `Ctrl+'` 一键开关 Margin/Padding/Outlines 装饰层，`Z` 升级为单击放大/`Alt+单击` 缩小/框选放大。 |
| **XAML6-CANVAS-05** | **P2** | 新增工具 | [CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L1699-L1707) | 渐变编辑仅在 Inspector 数值面板完成，且 `Pen Tool (P)` 只能盖印 2 个固定多边形。 | 1. 左侧工具栏新增 **`Gradient Tool`**，在选中元素画布上直接绘制可拖拽的 Linear/Radial 渐变轴、起止点、焦点与线上色标停靠点；<br>2. 升级 `Pen Tool (P)` 支持画布逐点点击/拖拽拉出贝塞尔曲线并闭合生成 `<Path>`。 |

### 4.2 域二：动画时间轴与关键帧编辑深度（`XAML6-TIMELINE`）

| 编号 | 优先级 | 性质 | 源码精确定位 | 现状实测问题 / 差距 | 目标设计规范（对标 Noesis Studio Timeline） |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **XAML6-TIMELINE-01** | **P0** | 缺陷修复 | [XamlHierarchyAndStatesPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlHierarchyAndStatesPane.rs#L3525-L3538)<br>[XamlHierarchyAndStatesPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlHierarchyAndStatesPane.rs#L3579-L3591) | `OnStoryboardDopeMouseWheel` 将 `Ctrl+滚轮` 错写成乘改 `_xamlSbDurationSec`（直接篡改动画总时长），导致放大检视关键帧时动画变短或拉长。 | 严格分离 **动画总时长（`Duration`）** 与 **时间轴视口缩放/平移（`pixelsPerSec` + `scrollOffsetSec`）**：`Ctrl+滚轮` 仅以鼠标时间点为中心缩放视口，中键/`Shift+滚轮` 水平平移，提供 `[Fit]` 一键适配全长按钮。 |
| **XAML6-TIMELINE-02** | **P1** | 核心补齐 | [XamlHierarchyAndStatesPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlHierarchyAndStatesPane.rs#L3593-L3745) | 仅支持单关键帧拖拽；所有轨道平铺显示，缺乏元素分组；无法框选多帧或复制粘贴关键帧。 | 1. 支持轨道区空白处 **Marquee 框选多关键帧**（`Shift+点击` 加选）、批量拖拽平移、`Alt+拖拽` 批量缩放时间跨度与 `Ctrl+C / Ctrl+V / Delete`；<br>2. 按目标元素 `▾ #ElementName` 聚合子属性轨道并支持折叠/静音（Mute）/锁定。 |
| **XAML6-TIMELINE-03** | **P1** | 语义升级 | [XamlHierarchyAndStatesPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlHierarchyAndStatesPane.rs#L3555-L3577)<br>[XamlVsmAndStoryboardCodec.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/editors/XamlVsmAndStoryboardCodec.hpp#L33-L52) | 缓动曲线绑定在“整条轨道”数组 `_sbTrackSplineSpecs[trackIdx]` 而非每个关键帧段；Storyboard 的 `BeginTime / RepeatBehavior / AutoReverse` 虽在 C++ 结构中建模，但时间轴 UI 未暴露操作入口。 | 1. 曲线抽屉改为作用于**当前选中关键帧段**（支持 `KeySpline` 贝塞尔 + 标准 `EasingFunction` 如 `Cubic / Back / Bounce / Elastic / Sine` + `Discrete` 阶跃）；<br>2. 时间轴顶栏补充 `Loop (RepeatBehavior)`、`PingPong (AutoReverse)` 与单轨 `BeginTime` 偏移条拖移。 |

### 4.3 域三：交互体系（VSM 进阶、EventTrigger 与 Behaviors 架构）（`XAML6-INTERACT`）

| 编号 | 优先级 | 性质 | 源码精确定位 | 现状实测问题 / 差距 | 目标设计规范（对标 Noesis Interactivity） |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **XAML6-INTERACT-01** | **P1** | 核心补齐 | [XamlVsmAndStoryboardCodec.cpp](file:///c:/Projects/AeroStudio/src/editor/editors/XamlVsmAndStoryboardCodec.cpp#L1382-L1460)<br>[XamlHierarchyAndStatesPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlHierarchyAndStatesPane.rs#L1962-L2107) | `VisualTransition` 仅支持 `<VisualTransition To="State" GeneratedDuration="..."/>`，无法针对特定状态切换（如 `MouseOver → Pressed` vs `Normal → MouseOver`）独立配置时长、缓动或过渡 Storyboard。 | 扩展 VSM 组视图支持 **`Default Transition`** + **状态对过渡（`From` / `To` / `GeneratedDuration` / `GeneratedEasingFunction` / 自定义过渡 `Storyboard`）**，并支持在时间轴直接编辑该过渡动画。 |
| **XAML6-INTERACT-02** | **P1** | 核心补齐 | [XamlVsmAndStoryboardCodec.cpp](file:///c:/Projects/AeroStudio/src/editor/editors/XamlVsmAndStoryboardCodec.cpp#L1896-L2088)<br>[XamlHierarchyAndStatesPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlHierarchyAndStatesPane.rs#L1650-L1739) | Triggers 仅支持 `<Trigger>` / `<DataTrigger>` + 单条 Setter 或 3 种 Action；完全缺少 `EventTrigger`（点击/加载/悬停/键盘）、多条件 `Condition` 及常用无代码 Action。 | 升级 Triggers 面板支持 **`EventTrigger`（`Click / Loaded / MouseEnter / MouseLeave / GotFocus`）** 与 **`KeyTrigger`**；支持单触发器挂载**多条 Condition + 有序多条 Actions**；扩充动作库至 `ControlStoryboardAction (Play/Stop/Pause/Resume)`、`GoToStateAction`、`PlaySoundAction`、`ChangePropertyAction`、`InvokeCommandAction`、`SetFocusAction`。 |
| **XAML6-INTERACT-03** | **P1** | 架构引入 | [XamlHierarchyAndStatesPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlHierarchyAndStatesPane.rs#L430-L445) | 尚无 Noesis/Blend 标志性的 `Interaction.Behaviors` 可视化附着机制，复杂交互（如拖拽面板、数值缓动滚动、输入过滤、按钮长按、鼠标跟随视差）只能手写代码或复制脚本。 | 引入轻量 **`Behaviors`** 面板区与 XAML `<i:Interaction.Behaviors>` 读写编解码：支持从项目扫描内置与用户自定义 Behavior 类，一键附着到选中元素并在右侧 Inspector 按 Schema 反射配置其属性。 |

### 4.4 域四：游戏 UI 渲染诊断视图、热重载与手柄焦点（`XAML6-DIAG`）

| 编号 | 优先级 | 性质 | 源码精确定位 | 现状实测问题 / 差距 | 目标设计规范（对标 Noesis Inspector） |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **XAML6-DIAG-01** | **P1** | 标杆杀手锏 | [CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L1400-L1440)<br>[ConsoleProfilerDebuggerPane.rs](file:///c:/Projects/AeroStudio/ui/shell/ConsoleProfilerDebuggerPane.rs#L665-L675) | XAML 设计器与 Play 运行态缺少面向 UI 的 GPU 渲染诊断覆盖层，设计师无法直观看到过绘（Overdraw）、合批断裂（Batch Breaks）或三角形密度。 | 在画布 `View ▾` 菜单及快捷热键中引入 Noesis Inspector 级 UI 诊断视图：<br>• **Wireframe (`Ctrl+Shift+W`)**：UI 三角网格线框；<br>• **Batches (`Ctrl+Shift+B`)**：按 DrawCall 合批随机染色并标注 Batch 计数；<br>• **Overdraw (`Ctrl+Shift+O`)**：透明/遮罩层数热力图；<br>• **Safe Area Guides**：主机 TV Title-Safe（90%）/ Action-Safe（95%）与移动端刘海/底部指示条安全区；<br>• **HUD 性能微条**：实时显示 DrawCalls / Triangles / VisualNodes / LayoutPass 耗时。 |
| **XAML6-DIAG-02** | **P1** | 联调闭环 | [CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L2770-L2790) | 交互预览（Interactive）与 Play 模式之间缺少“运行态 Live Visual Tree 拾取与热修改”探针，也缺乏修改 XAML 保存后保持当前导航/数据状态的无损热重载保障。 | 在 Play / Interactive 运行态支持 **Live Visual Tree Picker**（点击运行中控件定位源 XAML 行号与实时计算后属性/绑定值），并打通 **State-Preserving Hot Reload**（保存 `.xaml` 实时热替换模板与样式而不重置当前 ViewModel 状态）。 |
| **XAML6-DIAG-03** | **P2** | 游戏 UI 专属 | [XamlLanguageService.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/editors/XamlLanguageService.hpp#L158-L160) | 仅在 Schema 中反映 `IsTabStop`，缺少面向主机/手柄/键盘 UI 的焦点导航调试能力。 | 新增画布 **`Focus Graph` 焦点导航叠加层**：可视化绘制可聚焦控件的 `TabIndex` 序号与上下左右 `XYFocus` 跳转箭头；在 `Interactive` 模式下支持键盘方向键/模拟手柄 D-Pad 实测焦点移动并高亮死胡同节点。 |

### 4.5 域五：Resources / Design Tokens 与 Theme / Locale / RTL 预览（`XAML6-RES`）

| 编号 | 优先级 | 性质 | 源码精确定位 | 现状实测问题 / 差距 | 目标设计规范（对标 Noesis Resources & Localization） |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **XAML6-RES-01** | **P1** | 闭环补齐 | [XamlHierarchyAndStatesPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlHierarchyAndStatesPane.rs#L2112-L2238)<br>[SessionCommandsXaml.cpp](file:///c:/Projects/AeroStudio/src/editor/bindings/SessionCommandsXaml.cpp#L1429-L1448) | 1. 仅 `Local` 作用域纯色可原地编辑，`App / Merged` 外部字典与渐变/尺寸 Token 不可原地改；<br>2. 缺少资源拖拽到画布控件直接赋值；<br>3. 缺面板内搜索、新建/重命名/删除资源与 `MergedDictionaries` 挂载排序。 | 1. 支持**从 Resources 面板拖拽 `Brush / Style / Template` 直接落到画布元素或大纲节点**建立 `{DynamicResource}`（悬停高亮目标并预览效果）；<br>2. 打通跨文件 `App / Merged` 字典 Token 的安全回写（带 Undo）与颜色/数值/字体/间距分类新建与重命名；<br>3. 增加顶栏搜索过滤与 `MergedDictionaries` 可视化列表（增删与覆写顺序调整）。 |
| **XAML6-RES-02** | **P1** | 生产必备 | [CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L1758-L2007)<br>[CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L2357-L2402) | 顶栏已有 `[🎨 Theme ▾]` 换肤预览，但**缺少多语言（Locale）字典实时预览与 `RTL` 双向布局预览**；且画布容器目前硬编码 `FlowDirection = "LeftToRight"`。 | 在顶栏 `[🎨 Theme ▾]` 旁增设 **`[🌐 Locale ▾]`**（自动扫描 `Language-*.xaml` 字典一键切换预览文本长度溢出）与 **`[⇄ RTL]`** 开关（非破坏性对 Artboard 预览根注入 `FlowDirection="RightToLeft"`，实测阿拉伯语/希伯来语镜像布局，且不污染源 XAML）。 |

### 4.6 域六：Working With Data 与可参数化组件复用（`XAML6-DATA`）

| 编号 | 优先级 | 性质 | 源码精确定位 | 现状实测问题 / 差距 | 目标设计规范（对标 Noesis Working With Data） |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **XAML6-DATA-01** | **P2** | 设计师工作流升级 | [XamlDesignDataSynthesizer.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/editors/XamlDesignDataSynthesizer.hpp#L90-L150)<br>[XamlInspectorPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlInspectorPane.rs#L20-L35) | Sample Data 虽有预设与单字段覆写，但强依赖程序先定义 `.rs` ViewModel 或手编辑 JSON；无法无代码新建嵌套数据结构、枚举与增删集合列表项。 | 升级为独立/可停靠的 **Data Panel（Data Structures + Data Sets）**：支持设计师可视化定义 Struct/Enum/List 字段并编辑多套命名 DataSet（如“空背包 / 满背包 / 极端数值”），且支持**直接拖拽字段到画布**自动生成已绑定的 `TextBlock / Image / ProgressBar / ItemsControl`（并自动生成默认 `ItemTemplate`）。 |
| **XAML6-DATA-02** | **P1** | 组件化闭环 | [XamlTemplateAndResourceService.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/editors/XamlTemplateAndResourceService.hpp#L136-L142)<br>[SessionCommandsXaml.cpp](file:///c:/Projects/AeroStudio/src/editor/bindings/SessionCommandsXaml.cpp#L1073-L1178) | `Make Into UserControl...` 已能提取独立 `.xaml` 组件并注册进组件库，但外部实例化 `<local:SkillSlot />` 后无法在 Inspector 像原生控件一样配置自定义参数。 | 为 `UserControl` 增设 **`Exposed Properties`（暴露组件属性）** 面板：支持在组件内部一键将任意子元素属性提升为组件 `DependencyProperty`（自动生成对应 `.rs` 声明 + 内部 `{Binding RelativeSource=TemplatedParent/Self}`），外部选中该组件实例时即可在 Inspector 直接调参并支持数据绑定。 |

### 4.7 域七：结构化 Effects / Shaders、异形 Clip 与 3D Transforms（`XAML6-VFX`）

| 编号 | 优先级 | 性质 | 源码精确定位 | 现状实测问题 / 差距 | 目标设计规范（对标 Noesis Effects & 3D） |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **XAML6-VFX-01** | **P2** | 语义重构 | [XamlInspectorPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlInspectorPane.rs#L6116-L6119) | `Effect` 当前是 5 项枚举字符串（`None / DropShadowSoft / ...`），非标准 `<UIElement.Effect>` 对象树，无法精细调节投影/模糊参数，也无法挂载自定义 Shader 特效。 | 升级为标准 **`<UIElement.Effect>`** 卡片：支持切换与参数化编辑 `DropShadowEffect`（Color / Direction / ShadowDepth / BlurRadius / Opacity）、`BlurEffect`（Radius），以及可扩展的 **`ShaderEffect`**（反射项目注册的 UI Shader 参数，如描边、流光、色差、背景毛玻璃）。 |
| **XAML6-VFX-02** | **P2** | 表现力补齐 | [XamlInspectorPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlInspectorPane.rs#L6112-L6115) | 仅暴露 `ClipToBounds` 布尔开关，缺乏几何裁剪（`<UIElement.Clip>`）与透明度遮罩（`<UIElement.OpacityMask>`）的可视化配置。 | 新增 **Clipping & Masking** 子区：支持一键套用/编辑几何裁剪预设（圆角、圆形雷达、斜切进度条、自定义 Path Data）及渐变/图片 `OpacityMask`（常用于列表边缘渐隐、血条异形裁剪）。 |
| **XAML6-VFX-03** | **P2** | 表现力补齐 | [XamlInspectorPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlInspectorPane.rs#L4194-L4370) | 仅有 2D `RenderTransform`，不支持 3D 透视变换，科幻倾斜 HUD 与卡牌翻转难以在设计器直观排布。 | 在 Transform 卡片增加可折叠的 **`3D Projection`（PlaneProjection）**：提供 `RotationX / RotationY / RotationZ`、`CenterOfRotation (X,Y,Z)` 与 `GlobalOffsetZ` 调节，并支持画布透视外框预览与 Storyboard 关键帧录制。 |
| **XAML6-VFX-04** | **P2** | 文本排版 | [XamlInspectorPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlInspectorPane.rs#L4492-L4546) | 文本编辑以纯字符串 `Text` 为主，缺少游戏对话/技能描述高频使用的富文本内联（`Run / Bold / Foreground / InlineUIContainer`）快捷编辑与预览。 | 参照 Noesis `RichText` 体验，为 `TextBlock` 增加内联富文本语法高亮/预览支持与颜色/图标混排快捷片段（如伤害数字着色、按键图标内联）。 |

---

## 五、 取长补短的 5 条核心架构准则

1. **零破坏优先于功能堆叠（Integrity Over Breadth）**
   - 所有可视化直操工具（Path 顶点、9-Slice 导轨、时间轴缩放、资源回写）必须遵守无损 DOM 语义：绝不允许“拖一下把贝塞尔路径毁成折线”或“滚一下滚轮把动画时长改短”。
2. **Inspector-in-Viewport（把 Noesis Inspector 融进设计器画布）**
   - 不额外拆分独立调试器进程，直接把 `Overdraw / Batches / Wireframe / Safe Area / Focus Graph` 作为画布轻量叠加模式内建到设计器与 Play 视口，让“美观设计”与“渲染性能预算”在同一画面闭环。
3. **双轨协同：无代码交互 ⇄ RealScript 工程化**
   - 借鉴 Noesis 的 `Behaviors + EventTrigger + Data Panel` 让纯 UI 设计师可以零代码完成 80% 交互与动效原型；同时坚持输出标准、洁净、可被 RealScript `F12` 与 ViewModel 反射直接接管的 XAML，避免黑盒私有格式。
4. **游戏 UI 场景第一性原则**
   - 优先打通游戏研发最高频痛点：Live 3D 底图、9-Slice 可拖切片、Safe Area、多语言溢出 & RTL 镜像、手柄焦点图、ShaderEffect、以及 `<MotionView>` 矢量动效无缝嵌套。
5. **渐进复杂度（Simple by Default, Deep on Demand）**
   - 类似 V5 的可折叠曲线抽屉理念，新增的 `Behaviors`、`3D Projection`、`ShaderEffect`、`Focus Graph` 与 `Data Structures` 均采用按需展开或模式切换，确保小屏（`1440×860`）下画布依旧保持高信噪比。

---

## 六、 XAML Designer 6.0 四波次实施路线图与门禁

```mermaid
flowchart LR
    WA["Wave A (P0): 修复 Path/时间轴/9-Slice/Shape 缺陷与高频画布手感"] --> WB["Wave B (P1): UI 渲染诊断视图 (Overdraw/Batches/Wireframe) + Locale/RTL 预览"]
    WB --> WC["Wave C (P1): EventTrigger + Behaviors + VSM From->To + 专业 Dope Sheet + 资源拖拽闭环"]
    WC --> WD["Wave D (P2): Gradient/Pen 工具 + ShaderEffect/3D Projection + 无代码 Data Panel 与组件属性暴露"]
```

### Wave A（P0）：交互缺陷清零与高频画布手感打磨
- **覆盖台账**：`XAML6-CANVAS-01 ~ 04`、`XAML6-TIMELINE-01`
- **关键改动范围**：
  - [CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs)（SVG Path 完整解析与控制柄、9-Slice 4 边拖拽命中、`Alt+拖拽` 克隆、横竖屏翻转、`Z` 缩放与 `Ctrl+'` 装饰层开关）
  - [XamlHierarchyAndStatesPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlHierarchyAndStatesPane.rs)（解耦时间轴 `Duration` 与视口 `Zoom/Pan`）
  - [XamlDesignerController.cpp](file:///c:/Projects/AeroStudio/src/editor/editors/XamlDesignerController.cpp)（真实 `<Shape>` 模板与常用控件 Palette 扩容）
- **阶段门禁**：
  - 新增单测验证含 `M/L/H/V/C/Q/A/Z` 的 `Path.Data` 拖动顶点后其余段零丢失；
  - 验证时间轴 `Ctrl+滚轮` 不修改 `Storyboard` 时长；
  - 验证 `9-Slice` 拖拽生成合法 `L,T,R,B` 且不越界交叉；
  - 验证 `Alt+拖拽` 克隆保持撤销原子性。

### Wave B（P1）：Noesis Inspector 级诊断视图与多语/RTL 生产闭环
- **覆盖台账**：`XAML6-DIAG-01 ~ 02`、`XAML6-RES-02`
- **关键改动范围**：
  - 渲染桥与画布层（新增 `Wireframe / Batches / Overdraw / SafeArea` 视图开关与 HUD 性能统计微条；Play/Interactive 态 Live Visual Tree 拾取与保状态热重载）
  - [CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs) & [XamlDesignDataSynthesizer.cpp](file:///c:/Projects/AeroStudio/src/editor/editors/XamlDesignDataSynthesizer.cpp)（顶栏 `[🌐 Locale ▾]` 字典预览与 `[⇄ RTL]` 无损预览通道）
- **阶段门禁**：
  - 自动化测试验证切换 `Locale` 与 `RTL` 不污染源 `.xaml` 文本；
  - 验证诊断开关在画布与运行态正确回传 Batch/Overdraw/Node 统计并可无残留关闭。

### Wave C（P1）：Interactivity 2.0、专业时间轴、资源拖拽与组件属性暴露
- **覆盖台账**：`XAML6-INTERACT-01 ~ 03`、`XAML6-TIMELINE-02 ~ 03`、`XAML6-RES-01`、`XAML6-DATA-02`
- **关键改动范围**：
  - [XamlVsmAndStoryboardCodec.cpp](file:///c:/Projects/AeroStudio/src/editor/editors/XamlVsmAndStoryboardCodec.cpp)（`VisualTransition From/To/Easing/Storyboard`、`EventTrigger / KeyTrigger`、多 Action 与 `Interaction.Behaviors` 编解码）
  - [XamlHierarchyAndStatesPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlHierarchyAndStatesPane.rs)（Dope Sheet 框选/复制/元素分组/逐关键帧缓动；Resources 拖拽赋值、搜索与跨字典编辑）
  - [XamlTemplateAndResourceService.cpp](file:///c:/Projects/AeroStudio/src/editor/editors/XamlTemplateAndResourceService.cpp)（`UserControl` `DependencyProperty` 属性暴露向导）
- **阶段门禁**：
  - 编解码 Round-Trip 单测覆盖 `VisualTransition(From/To)`、`EventTrigger`、`Interaction.Behaviors` 与多关键帧段缓动；
  - 验证 `UserControl` 暴露属性后外部实例可绑定且保存回源无损。

### Wave D（P2）：高阶视觉表现力与无代码 Data 建模工作台
- **覆盖台账**：`XAML6-CANVAS-05`、`XAML6-DIAG-03`、`XAML6-DATA-01`、`XAML6-VFX-01 ~ 04`
- **关键改动范围**：
  - 画布内 `Gradient Tool` 句柄与自由 `Pen Tool` 曲线绘制；
  - `<UIElement.Effect>`（`DropShadowEffect / BlurEffect / ShaderEffect`）、异形 `Clip / OpacityMask`、`3D PlaneProjection` 与 `RichText` 排版；
  - **Data Structures / Data Sets** 可视化建模面板（拖拽字段自动生成绑定控件）与手柄 `Focus Graph` 焦点导航叠加层。
- **阶段门禁**：
  - 全量 CTest（`authoring_controllers_tests`、`editorkit_workbench_tests` 等）与 Unified Workbench E2E 门禁全绿；
  - 同步补齐 `ui/Language-en.xaml`、`ui/Language-zh.xaml`、`ui/Language-jp.xaml`、`ui/Language-ar.xaml` 词条并校验无缺键。

## 2026-12-16 收口状态入口

本文保留原始审查与目标路线图。实际完成范围、分批 Windows 自动验证、未交付能力和待做的实机验收，请见 [V6 收口状态](STUDIO_XAML_DESIGNER_V6_STATUS.md)；当前未暂存/未跟踪文件及后续拆分建议见 [工作树快照](STUDIO_XAML_DESIGNER_V6_WORKTREE.md)。此处不把规划目标视为已交付。
