# AeroStudio XAML 设计器专业级深度审查报告与演进蓝图（XAML Designer 5.0）

- **审查视角**：资深 XAML / 游戏 UI 设计师 & 设计工具架构师视角
- **审查对象**：`AeroStudio` 内置 XAML 设计器全栈（`ui/shell/CodeAndXamlPane.rs`、`ui/shell/XamlInspectorPane.rs`、`ui/shell/XamlHierarchyAndStatesPane.rs`、`ui/shell/ContextInspectors.rs`、`src/editor/editors/Xaml*.cpp`、`src/editor/bindings/SessionCommands.cpp`）
- **对标基准**：
  - **NoesisGUI Studio (2025/2026)**：现代 Figma/Rive 式高信噪比画布、悬停显框、Design Tokens 实时联动、多主题换肤预览、9-Slice 九宫格切图、组件化复用（Components）与画布内一键交互预览（Interactive Play）。
  - **Microsoft Blend for Visual Studio**：严谨的 XAML 工程语义、8×8 Property Peg 属性来源钉、`d:IsHidden / d:IsLocked / d:DesignWidth` 设计期无损隔离、全路径 Scope 面包屑孤立编辑、画布四边 Margin 锁链钉、`ControlTemplate + DataTemplate + ItemsPanel` 三大模板流、正交分组 VSM（含 `Base` 基态与 `VisualTransition`）及无代码 Trigger/Behavior 动作。
- **演进目标**：在现有 XAML Designer 4.0 功能底座上，彻底根除“程序员调试感 UI、伪默认状态与运行期属性污染”，跃迁至**“专业设计师零学习成本肌肉记忆、高信噪比界面美学、工业级模板/动效/数据闭环”**的 **XAML Designer 5.0**。

---

## 一、 设计对齐决议总表（Design Alignment Ledger）

经逐分支深度对焦，确立以下 10 项核心架构与交互决议作为后续研发唯一准绳：

| 编号 | 决策域 | 敲定方案 |
| :--- | :--- | :--- |
| **D1** | **核心定位与设计哲学** | **Noesis Studio 视觉交互 + Blend 深度语义融合**：画布与面板追求克制高信噪比、现代盒模型与丝滑直接操纵；底层完整保留并强化 Blend 的 Property Peg 值溯源、`d:*` 设计期隔离、嵌套模板作用域与 VSM/RenderTransform 语义。 |
| **D2** | **画布降噪与双模操纵** | 默认隐藏未选中元素的常驻蓝色线框（仅悬停、拖拽、选中父容器或开启 Outlines 开关时显示）；选中框四边直接挂载**可点击 Margin 锚点锁链钉（On-Canvas Pin Stubs）**；严格分离 **Layout 选择工具（`V`）** 与 **RenderTransform 自由变换工具（`E`）**，且动画录制期间平移/缩放默认写入 `RenderTransform` 防止布局重排抖动。 |
| **D3** | **大纲 `d:*` 隔离与面包屑** | Hierarchy 眼睛与锁定切换统一读写设计期属性 **`d:IsHidden="True"` / `d:IsLocked="True"`**（自动维护 `xmlns:d` 与 `mc:Ignorable="d"`，绝不覆写生产 `Visibility` 或冲毁 `{Binding}`）；树行右侧固定显隐/锁定槽并展示「绑定 / 自定义样式 / 模板下钻 `▸`」语义微标；解除顶栏面包屑 `96px` 限宽，支持完整作用域回退。 |
| **D4** | **三大模板与组件复用支柱** | 在既有 `ControlTemplate` 基础上，补齐集合控件（`ItemsControl / ListBox / ComboBox`）的 **`ItemTemplate (DataTemplate)` + `ItemsPanel` + `ItemContainerStyle`** 一键创建、孤立下钻与多条集合假数据自动渲染；新增 **`Make Into UserControl...`** 将选中子树抽离为独立可复用 `.xaml` 组件并自动注册进组件库。 |
| **D5** | **右侧检视器专业微交互** | ① 根除非尺寸属性的伪 `"Auto"` 显示（未显式赋值时以浅灰展示真实 XAML 默认值，如 `Opacity: 100%`、`Glow: 0`），补齐 `MinHeight / MaxHeight`；② 画笔区顶部改为 **`Background / BorderBrush / Foreground` 三色块并排直览一键切换条**；③ `Margin / Padding / CornerRadius / BorderThickness` 统一支持 **`[🔗 单值统一 ⇄ ⊞ 四边/四角独立]`** 联动拖改；④ `Transform` 升级为位移/等比缩放/旋转/斜切 + **九宫格枢轴点（9-Point Origin）**；⑤ 绑定器扩充 **`ElementName` 画布吸管、`RelativeSource` 与 `Converter`**。 |
| **D6** | **Design Tokens 与换肤预览** | `Resources` 面板升级为按「颜色画笔 / 尺寸字号 / Style 与模板」分组的可交互 **Design Tokens 面板**，支持面板内直接调色/改值并实时联动整张画布、显示引用计数与失效告警；支持将 `Style / Brush` 直接拖向画布控件赋值；顶栏新增 **Theme ResourceDictionary 主题皮肤一键切换预览**。 |
| **D7** | **VSM、交互行为与宽幅时间轴** | ① 彻底清除无动画文档的伪造 `Opacity / ScaleX` 默认轨道，改为清爽空状态引导；② VSM 升级为含 **`Base（回归基态）`** 的可折叠 `VisualStateGroup` 树，支持跨组正交状态同时叠加预览及特定状态对（如 `MouseOver → Pressed`）独立过渡时长；③ 贝塞尔曲线面板改为**按需展开抽屉/浮层**，释放时间轴全宽支持按元素分组轨道、框选关键帧与 `Ctrl+滚轮` 时间缩放；④ `Triggers` 扩充无代码动作（`PlayStoryboard`、`GoToState`、`PlaySound`）。 |
| **D8** | **9-Slice、遮罩、特效与路径** | 聚焦游戏与现代高表现力 UI 四件套：补齐 **`9-Slice` 九宫格切图画布导轨编辑**、**`Clip / OpacityMask` 异形裁剪遮罩容器**、结构化 **`Effect` 特效卡（`DropShadowEffect` / `BlurEffect`）** 以及 **`Path` 锚点/贝塞尔手柄直接编辑（`A` 工具）**。 |
| **D9** | **顶栏去重、Grid 尺与响应式测试** | ① 消除顶栏两个 `"Design"` 重名冲突：交互测试开关改为清晰胶囊 **`[▶ Interactive]`**，分屏视图改为 **`[Canvas | Split ▾ | XAML]`**；② 加宽优化左侧/顶部 Grid 轨道尺，补齐 Blend 经典 **`[★ * | 🔒 px | ↔ Auto]` 锁头切换图标**与剪刀切分光标；③ 支持**直接拖拽画板（Artboard）右/下边缘连续缩放尺寸**测试响应式自适应（写入 `d:DesignWidth/Height`）；④ Split 代码区增加行内颜色小色块且画布点选绝不抢夺代码输入焦点。 |
| **D10** | **交付形态与分波次施工** | 先交付本源码级审查报告与四波次升级蓝图，审阅确认后按 Wave 1 → Wave 4 分阶段高质量闭环并配套自动化测试验收。 |

---

## 二、 与 Blend / Noesis Studio 全维度横向对标矩阵

### 2.1 已具备且须继续放大的架构优势（Verified Strengths）
在源码走查中，当前设计器已拥有多项超越普通自研 UI 工具的坚实能力，重构中须完整保留：
1. **3D/2D 实时关卡底图叠合（Live Scene Backdrop）**：在真实游戏渲染画面之上直接排版 HUD（[CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L1639-L1650)），天然优于独立窗口脱离场景盲调的外部工具。
2. **6 态 8×8 Property Peg 属性来源钉底座**：[XamlDesignerController.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/editors/XamlDesignerController.hpp#L128-L135) 已精准建模 `Default / Local / Resource / Binding / TemplateBinding / Animated` 六种值来源及右键提取菜单。
3. **无损 XAML 增量补丁与 `d:*` 预览合成通道**：[XamlDesignDataSynthesizer.cpp](file:///c:/Projects/AeroStudio/src/editor/editors/XamlDesignDataSynthesizer.cpp#L948-L1035) 已实现不污染源文本的 `BuildDesignTimePreviewXaml` 合成管线，以及 `ControlTemplate` 的 `PART_*` 契约诊断与一键补全（[XamlHierarchyAndStatesPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlHierarchyAndStatesPane.rs#L264-L369)）。
4. **XAML ⇄ RealScript (`.rs`) 语言服务穿透**：`F12` 跨语言跳事件函数/资源定义、ViewModel 属性自动反射与代码分屏（`Split .rs`）联调已打通。

### 2.2 核心专业体验差距矩阵

| 专业维度 | Blend / Noesis Studio 行业标杆体验 | AeroStudio 当前实现现状（截图 + 源码诊断） | 差距等级 |
| :--- | :--- | :--- | :--- |
| **状态诚实度与默认语义** | 未赋值属性浅灰显示真实默认值；无动画时时间轴为空白引导态，绝不误报动画钉 | `InitDefaultStoryboardTracks` 注入 `target=""` 假轨道导致根 `<Window>` 的 `Opacity` 误亮紫色动画钉；`Opacity/Glow` 未设时显示 `Auto` | **P0 信任度致命伤** |
| **设计期显隐/锁定隔离** | 大纲眼睛写 `d:IsHidden="True"`，锁定写 `d:IsLocked="True"`，丝毫不改运行时属性 | 眼睛直接增删生产代码 `Visibility="Collapsed"`（会冲毁 `{Binding}`）；锁定仅存内存重启即丢 | **P0 生产事故隐患** |
| **画布信噪比与双模操纵** | 悬停才显辅助线框；四角/四边直接点锁链切 Stretch；区分 Layout 与 RenderTransform 工具 | 全局所有节点常驻蓝框叠网格噪音大；四边锚点线不可点；缺少独立 RenderTransform 操纵工具 | **P0 视觉与手感** |
| **顶栏命名与面包屑空间** | 完整 `Page ▸ ListBox ▸ ItemTemplate ▸ Border` 面包屑；编辑态与交互运行态语义分明 | 面包屑被写死 `MaxWidth=96px` 严重截断；同一条 32px 顶栏左右各有一个 `"Design"` 按钮且滑块压字 | **P0 界面硬伤** |
| **检视器画笔与盒模型操作** | 三画笔（背景/边框/前景）色块并排一键切；边距/圆角支持「单值拖改 ⇄ 四边独立」切换 | 切画笔需点下拉框；缺少 `Min/MaxHeight`；`CornerRadius/BorderThickness` 只能手敲文本 | **P1 高频效率** |
| **集合数据模板与组件化** | 一键下钻 `DataTemplate / ItemsPanel` 并自动铺满示例列表项；选中子树一键转 `UserControl` | 仅有 `ControlTemplate`；列表/背包条目无法孤立可视化排布；复合节点无法一键抽离为组件 | **P1 核心能力断层** |
| **Design Tokens 与多主题** | 资源面板直接调色全局联动预览，支持拖拽赋样式与顶栏一键切换深浅色/阵营主题字典 | 资源面板只读展示键名，改色需跳源码；无资源拖入画布交互与多主题字典预览切换器 | **P1 规模化生产** |
| **VSM、行为与时间轴空间** | 含 `Base` 基态的可折叠正交状态组 + 状态对过渡时长 + 无代码动作；宽幅可缩放时间轴 | 状态平铺重复组名前缀、无 `Base` 退出态；`238px` 曲线框常驻挤扁轨道；Triggers 仅能设静态值 | **P1 动效工作流** |
| **9-Slice、遮罩与路径编辑** | 画布导轨直接调图片九宫格 `9-Slice`、遮罩裁剪、投影模糊卡片与 Path 锚点拖拽 | 钢笔仅能盖印 2 个固定图形预设；无 9-Slice 可视化导轨、无裁剪容器与结构化 Effect 卡片 | **P2 视觉表现力** |

---

## 三、 全量源码级审查与功能强化台账（共 24 项）

> [!IMPORTANT]
> 以下 24 项问题与强化点均已完成源码级精确定位，按 7 大子域归档，作为 Wave 1–4 逐项研发与回归测试台账。

### 3.1 域一：状态诚实性与 `d:*` 设计期无损隔离（Data Integrity & Design-Time Isolation）

| 编号 | 优先级 | 源码精确定位 | 现状问题诊断 | 目标设计规范（Blend / Noesis 标准） |
| :--- | :--- | :--- | :--- | :--- |
| **XAML-INT-01** | **P0** | [XamlHierarchyAndStatesPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlHierarchyAndStatesPane.rs#L1698-L1732)<br>[XamlHierarchyAndStatesPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlHierarchyAndStatesPane.rs#L2004-L2019) | `InitDefaultStoryboardTracks()` 在文档无 `<Storyboard>` 时硬塞两条 `target=""` 的 `Opacity` 与 `ScaleX` 假轨道，配合 `FindActiveStoryboardTrackIndex` 的 `tgt.Length == 0` 兜底匹配，导致任意选中元素（如截图中的 `<Window>`）都被误判为拥有紫色动画钉，时间轴也显示虚假关键帧。 | 1. 彻底废除伪造轨道初始化：当 `_sbHasDomTracks == false` 时清空 `_sbTrack*` 数组，时间轴渲染清爽空状态引导（`No Active Storyboard · Click [+ Storyboard] or toggle [● Record] on a VisualState`）；<br>2. `FindActiveStoryboardTrackIndex` 仅在根级无名轨道确实存在于真实 DOM Storyboard 时才允许空 `TargetName` 匹配根元素，严禁跨子元素通配污染。 |
| **XAML-INT-02** | **P0** | [XamlInspectorPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlInspectorPane.rs#L1592-L1668)<br>[XamlInspectorPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlInspectorPane.rs#L4234-L4235) | `MakeXamlScrubberRow` 将“允许点击重置移除属性”与“未赋值显示 `Auto` 占位词”强耦合（`allowAutoReset = true`），导致截图中 `Opacity` 显示为 `α Auto`、`Glow` 显示为 `G Auto`、`Spacing` 与 `StrokeWidth` 也显示 `Auto`，违背 XAML 类型系统。 | 拆分 `isAutoDimension`（仅 `Width / Height` 等 `Length` 属性为 `true`，未赋值显示 `Auto` 与 `[A]` 按钮）与 `hasExplicitValue`（`Opacity / Glow / Spacing / StrokeThickness / FontSize / Speed` 未显式设置时，以浅灰字体显示真实默认数值如 `1.00` / `0.0`，重置操作统一归入右侧 Property Peg 的 `Reset to Default`）。 |
| **XAML-INT-03** | **P0** | [SessionCommands.cpp](file:///c:/Projects/AeroStudio/src/editor/bindings/SessionCommands.cpp#L8171-L8189)<br>[XamlDesignDataSynthesizer.cpp](file:///c:/Projects/AeroStudio/src/editor/editors/XamlDesignDataSynthesizer.cpp#L987-L1002) | `xaml_toggle_element_visibility` 直接在源文档读写 `Visibility="Collapsed"`：若控件原本绑定了 `Visibility="{Binding IsHudVisible}"`，点一下大纲眼睛就会永久抹掉生产绑定。 | 1. Hierarchy 眼睛按钮改为切换 **`d:IsHidden="True"`**（若根元素尚无 `xmlns:d` 与 `mc:Ignorable="d"` 则无损自动补齐命名空间声明）；<br>2. 在 `BuildDesignTimePreviewXaml` 中识别 `d:IsHidden="True"` 并在预览 DOM 上注入隐藏态，而源文档运行时 `Visibility` 毫发无损；大纲眼睛图标对 `d:IsHidden` 显示琥珀色斜杠眼徽章，区分于运行时 `Visibility="Collapsed"` 的半透明态。 |
| **XAML-INT-04** | **P1** | [SessionCommands.cpp](file:///c:/Projects/AeroStudio/src/editor/bindings/SessionCommands.cpp#L8190-L8198)<br>[XamlDesignerController.cpp](file:///c:/Projects/AeroStudio/src/editor/editors/XamlDesignerController.cpp#L2618-L2637) | 控件锁定状态仅存于内存集合 `lockedElementIds_`，文档重新加载、格式化或重启编辑器后背景底图/装饰框锁定全部丢失。 | 将锁定状态双向同步至 **`d:IsLocked="True"`**（加载 XAML 时自动从 DOM 恢复 `lockedElementIds_`，`BuildDesignTimePreviewXaml` 自动剥离 `d:IsLocked` 零运行时开销）。 |

### 3.2 域二：画布视觉降噪、四边锚点钉、Grid 轨道尺与双模变换（Artboard, Rails & Transform）

| 编号 | 优先级 | 源码精确定位 | 现状问题诊断 | 目标设计规范（Noesis Studio + Blend 标准） |
| :--- | :--- | :--- | :--- | :--- |
| **XAML-ART-01** | **P0** | [CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L5124-L5190) | 1. 所有未选中元素无差别常驻绘制 `subtleWire` 蓝色线框；<br>2. 背景网格常驻高对比度实线格，与深蓝 UI 控件边框叠加成视觉噪点网。 | 1. **渐进式线框（Progressive Outlines）**：默认隐藏非选中兄弟元素线框，仅绘制：① 当前选中元素主框、② 鼠标悬停元素高亮框与 `<Tag>` 微胶囊、③ 当前选中元素的直接父容器虚线参考框、④ 拖拽排布期间的兄弟对齐框（另在 `View ▾` 菜单保留 `Always Show Layout Outlines` 开关）；<br>2. 背景网格降级为极低对比度微点阵（Dot Matrix）或仅在开启 `8px Grid Snap` 时浮现柔和参考格，突出画板主体明暗对比。 |
| **XAML-ART-02** | **P0** | [CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L5348-L5368)<br>[XamlDesignerController.cpp](file:///c:/Projects/AeroStudio/src/editor/editors/XamlDesignerController.cpp#L1957-L2026) | 画布选中框四边的蓝色 Margin 距离线仅作只读展示，无法像 Blend 那样直接在画布边缘点击小锁链/图钉切换 `Left / Top / Right / Bottom` 贴边或双向 `Stretch`。 | 在选中框四边中点外侧（或距父容器锚点连线端）绘制可命中点击的 **On-Canvas Anchor Pin Stubs（实心锁链 = 锁定边距，空心断开 = 浮动自适应）**，左键单击即调用 `ToggleMarginAnchorChain` 实时切换单边停靠与两端 `Stretch` 并保持视觉位置零跳变。 |
| **XAML-ART-03** | **P1** | [CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L1565-L1569)<br>[XamlDesignerController.cpp](file:///c:/Projects/AeroStudio/src/editor/editors/XamlDesignerController.cpp#L3452-L3622) | 左侧工具条仅有 `Selection (V)` 与 `Direct Selection (A)`，缩放手柄永远修改 `Width / Height / Margin`，缺少专门操纵 `RenderTransform` 的工具；做缩放/位移动效时直接拉框会触发父 `StackPanel/Grid` 子项连锁挤动。 | 1. 左侧工具栏新增 **`Transform Tool (E)`**（操纵 `RenderTransform` 的 `TranslateX/Y`、`ScaleX/Y`、`SkewX/Y`、`RotateAngle` 及可拖拽 `RenderTransformOrigin` 枢轴十字）；<br>2. 当处于 **VSM / Storyboard 录制态** 时，画布拖拽平移与等比缩放默认路由至 `RenderTransform` 通道（按住修饰键才允许改 Layout 属性），保障 UI 动效零重排丝滑性能。 |
| **XAML-ART-04** | **P1** | [CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L5192-L5258) | 左侧垂直 Grid 轨道尺仅 `17px` 宽，硬塞横向 `"Auto"` 字符严重局促；轨道尺仅能点文字弹窗或拖分割线，缺少直观模式锁头与切分预览。 | 1. Grid 轨道尺扩容至 `22px` 舒适尺寸，长文本自适应缩写或纵向居中排布；<br>2. 每段轨道胶囊内显示清晰的 **`★`（Star 比例）/ `🔒`（Pixel 像素）/ `↔`（Auto 自适应）** 微图标，单击图标快速循环切换模式，双击胶囊内联输入精确数值（如 `2*` 或 `240`）；<br>3. 鼠标移入轨道尺空白处显示虚线剪刀切分游标与实时像素刻度，单击一键添加 `RowDefinition / ColumnDefinition`。 |
| **XAML-ART-05** | **P1** | [CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L2113-L2168) | 分辨率预设只能从菜单离散跳变（`800x450`、`1920x1080`），无法连续拖拽画板边缘检验内部自适应布局在极端宽高比下的伸缩表现。 | 在画板（Artboard）右边缘、下边缘及右下角外侧增设 **Artboard Resize Grip 手柄**：拖拽即可连续缩放画板尺寸实时预览内部 `Grid *` 与锚点响应，松手将尺寸同步至根元素 `d:DesignWidth / d:DesignHeight`，并在顶栏分辨率胶囊提供一键重置回标准预设（`1080p / 720p / Ultrawide 21:9 / Mobile`）。 |

### 3.3 域三：顶栏信息架构减法、全路径面包屑与双栏代码协同（Chrome, Scope & Split UX）

| 编号 | 优先级 | 源码精确定位 | 现状问题诊断 | 目标设计规范（高信噪比现代工作台标准） |
| :--- | :--- | :--- | :--- | :--- |
| **XAML-CHR-01** | **P0** | [CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L1080-L1127)<br>[CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L1426-L1451) | 1. 左侧 `_btnXamlPreviewToggle`（`54px` 宽）内部滑块（`14×16`）直接压在文字 `"Design"` 之上；<br>2. 右侧分屏胶囊首项也叫 `"Design"`，同一条 32px 工具栏同时出现两个 `"Design"` 按钮，语义高度混淆。 | 1. 左侧交互运行开关重构为高辨识度单态/激活态胶囊 **`[▶ Interactive]`**（激活时变为翠绿高亮 `[■ Exit Interactive]` 并在画布四周渲染柔和绿框提示，按 `F5` 或点击秒进画布真交互点击测试，`Esc` 秒退编辑态）；<br>2. 右侧视图切换正名为 **`[Canvas | Split ▾ | XAML]`**。 |
| **XAML-CHR-02** | **P0** | [CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L1054-L1065)<br>[CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L3595-L3654) | `_xamlBreadcrumbPanel.MaxWidth = 96.0f` 将作用域面包屑卡死在 `96px` 内，下钻 `ControlTemplate` 或多层容器后路径全部被裁切，且顶部又重复出现一条 `_xamlIsolationBanner` 占用纵向高度。 | 1. 解除面包屑 `96px` 死限（升级为自适应弹性宽度，超长时中间层级智能折叠为 `… ▾` 下拉跳级菜单），完整呈现 `Window ▸ #MainStatsCard ▸ #BoostButton ▸ [Template: ButtonStyle] ▸ PART_Border`；<br>2. 将独立占高 `26px` 的 `_xamlIsolationBanner` 融合收拢进面包屑模板高亮胶囊与 `[↩ Exit Scope]` 按钮，把宝贵纵向画布空间还给设计师。 |
| **XAML-CHR-03** | **P1** | [CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L5078-L5088)<br>[ContextInspectors.rs](file:///c:/Projects/AeroStudio/ui/shell/ContextInspectors.rs#L1142-L1315) | 1. `HostSetXamlSelectionAdornerEx` 每次刷新装饰框都会强制调用 `XamlCodeWorkbench.SetCaretPosition`，在 Split 模式下容易干扰代码编辑滚动位置与选区；<br>2. Hierarchy 树节点缺少「含数据绑定 / 含自定义样式 / 可下钻模板」的视觉微标。 | 1. **焦点感知双向同步**：当焦点在 `XamlCodeWorkbench` 内时，绝不因画布刷新反向重置代码光标；画布点选元素时代码区平滑滚动居中并以柔和左边条高亮对应标签起止行；代码区为 `#RRGGBB` 与 `{DynamicResource}` 渲染行内微色块；<br>2. Hierarchy 树行补齐轻量微徽章（金色链条 = 含 `{Binding}`，紫标 `T▸` = 点击直接下钻编辑 `ControlTemplate / ItemTemplate`）。 |

### 3.4 域四：右侧 Inspector 检视器重构（Brushes, Box Model, Transform & Binding）

| 编号 | 优先级 | 源码精确定位 | 现状问题诊断 | 目标设计规范（Noesis + Blend 精华融合） |
| :--- | :--- | :--- | :--- | :--- |
| **XAML-INSP-01** | **P1** | [XamlInspectorPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlInspectorPane.rs#L3698-L3835) | `Brushes & Appearance` 顶部用下拉菜单每次只露一个目标属性（如 `Background`），查看或对比 `BorderBrush` 与 `Foreground` 需多次开合菜单。 | 顶部升级为 **Blend 式三槽并排色块切换条** `[■ Background] [□ Border] [A Foreground]`（Shape 类自动切换为 `[■ Fill] [□ Stroke]`）：一眼同屏总览三个通道的实时颜色/渐变/资源状态，1 次点击无缝切入对应调色面板。 |
| **XAML-INSP-02** | **P1** | [XamlInspectorPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlInspectorPane.rs#L4305-L4457) | 1. `Padding` 四列窄框拥挤，且调整等距内边距需改 4 次数字；<br>2. `CornerRadius` 与 `BorderThickness` 是纯文本输入框；<br>3. 仅有 `MinWidth / MaxWidth`，缺失 `MinHeight / MaxHeight`。 | 1. 为 `Margin`、`Padding`、`BorderThickness` 与 `CornerRadius` 全面引入 **`[🔗 单值统一拖改 ⇄ ⊞ 四边/四角展开]`** 模式（当四边相等时默认以清爽单值 Scrubber 呈现，点 `[⊞]` 展开四向独立微调）；<br>2. 在尺寸区补齐紧凑的 `MinH / MaxH`（可与 `MinW / MaxW` 收纳于 `[Constraints ▾]` 或双行对称网格）。 |
| **XAML-INSP-03** | **P1** | [XamlInspectorPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlInspectorPane.rs#L4626-L4641) | `Transform & Render` 卡片中 `RenderTransform` 仅为一维字符串摘要行，`Pivot` 需要手调 `0.5, 0.5` 两个浮点数。 | 重构为直观的 **2D Transform 复合卡**：`Translate (X, Y)`、`Scale (X, Y + [🔗 等比锁])`、`Rotate (°)`、`Skew (X°, Y°)`，右侧搭配可视化的 **3×3 九宫格枢轴点选择器（9-Point Origin Grid）**，单击任一角/边/中心点自动换算 `RenderTransformOrigin`（如 `(0,0)`、`(0.5,0.5)`、`(1,1)`）。 |
| **XAML-INSP-04** | **P1** | [XamlInspectorPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlInspectorPane.rs#L562-L848) | `XamlBindingBuilderPopup` 仅聚焦 ViewModel 属性列表与 `Mode / StringFormat / FallbackValue`，缺少跨控件绑定、模板父级绑定与值转换器配置。 | 升级 **Data Binding Builder 2.0**：顶部切换数据源标签页 **`[DataContext (MVVM)] | [ElementName (带画布吸管拾取控件)] | [RelativeSource (Self / TemplatedParent / Ancestor)]`**，底部补齐项目中已注册 `Converter` 下拉选择、`ConverterParameter` 与 `UpdateSourceTrigger` 选项。 |

### 3.5 域五：模板三支柱、组件化与 Design Tokens 换肤（Templates, Components & Tokens）

| 编号 | 优先级 | 源码精确定位 | 现状问题诊断 | 目标设计规范（企业级资产复用标准） |
| :--- | :--- | :--- | :--- | :--- |
| **XAML-TPL-01** | **P1** | [XamlTemplateAndResourceService.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/editors/XamlTemplateAndResourceService.hpp#L88-L120)<br>[SessionCommands.cpp](file:///c:/Projects/AeroStudio/src/editor/bindings/SessionCommands.cpp#L8360-L8410) | 仅支持单控件 `ControlTemplate` 副本生成；选中 `ItemsControl / ListBox / ComboBox` 时，无法创建或孤立编辑 `ItemTemplate (DataTemplate)` 与 `ItemsPanel (ItemsPanelTemplate)`，画布上空列表一片空白无法预览排版。 | 1. 右键与检视器头部模板菜单扩展为分层结构：`Edit ControlTemplate ▸`、`Edit ItemTemplate (DataTemplate) ▸`、`Edit ItemsPanel (Stack / Wrap / UniformGrid) ▸`；<br>2. 在 `XamlDesignDataSynthesizer` 中为集合控件自动合成 3~5 条结构化示例集合项，使列表在主画布呈现多行网格真实排列，下钻进入 `DataTemplate` 时聚焦单条目卡片精修。 |
| **XAML-TPL-02** | **P1** | [XamlDesignerController.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/editors/XamlDesignerController.hpp#L355-L360)<br>[CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L1946-L2110) | 复合 UI 节点（如血条组合、技能槽、弹窗头）只能用 `Wrap in Grid` 包裹或复制粘贴 XML，缺少 Blend / Noesis 的 **`Make Into UserControl...`** 组件抽离闭环。 | 新增 **`Make Into UserControl / Component...`** 重构命令：将当前选中子树连同引用的局部资源一键提取保存为 `ui/components/<Name>.xaml`（及可选 `.rs` 交互脚本），原位置无损替换为 `<local:Name .../>` 实例，并立即刷新注册进左侧 `[+] Insert Component -> UserControls` 分类面板供拖拽复用。 |
| **XAML-TPL-03** | **P1** | [XamlTemplateAndResourceService.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/editors/XamlTemplateAndResourceService.hpp#L50-L82)<br>[XamlHierarchyAndStatesPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlHierarchyAndStatesPane.rs#L1601-L1692) | `Resources` 面板缺乏分类、搜索、内联编辑、拖拽赋值及多主题字典换肤预览能力。 | 1. **Design Tokens 交互化**：按 `Colors & Brushes / Metrics & Fonts / Styles & Templates` 分组，点击色块直接弹出调色器修改资源字典源定义并实时重绘整张画布，每行显示引用计数（如 `Used ×6`）与未解析警告；<br>2. **拖拽直赋**：支持从资源面板拖 `Brush` 或 `Style` 落到画布任一元素自动建立 `{DynamicResource}`；<br>3. **Theme Switcher**：顶栏 `Data` 胶囊旁新增 `[🎨 Theme ▾]`，自动扫描项目内主题 `ResourceDictionary`（如 `ThemeDark / ThemeLight / FactionCyber`）一键切换预览换肤。 |

### 3.6 域六：VSM 正交状态机、无代码 Triggers 与宽幅时间轴（VSM, Interactions & Timeline）

| 编号 | 优先级 | 源码精确定位 | 现状问题诊断 | 目标设计规范（Blend VSM + Rive 时间轴标准） |
| :--- | :--- | :--- | :--- | :--- |
| **XAML-ANIM-01** | **P1** | [XamlHierarchyAndStatesPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlHierarchyAndStatesPane.rs#L1508-L1596)<br>[XamlVsmAndStoryboardCodec.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/editors/XamlVsmAndStoryboardCodec.hpp#L158-L192) | 1. VSM 状态平铺成 `CommonStates / Normal` 字符串列表，无分组折叠、无 `Base` 基态行（一旦点了某个状态无法干净退回无状态基态编辑）；<br>2. 无法跨不同状态组同时激活预览（如 `MouseOver` + `Checked`）；<br>3. 仅有组级默认过渡秒数，无特定状态对 `From -> To` 过渡配置。 | 1. 顶部置顶独立的 **`[◎ Base (Default Layout)]`** 行，点击即刻退出所有状态预览与录制，安全编辑底层基础 XAML；<br>2. 按 `VisualStateGroup` 渲染可折叠树头（带组级默认过渡秒数与 `[+ State]`），支持**不同 Group 各自独立勾选一个激活状态叠加预览**；<br>3. 状态行支持展开添加特定 `VisualTransition`（如 `MouseOver → Pressed : 0.06s CubicOut`）。 |
| **XAML-ANIM-02** | **P1** | [XamlHierarchyAndStatesPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlHierarchyAndStatesPane.rs#L2829-L2925) | 1. 右侧 `238px` 缓动曲线卡片永久写死列宽 `"*,238"`，在小屏下将左侧 Dope Sheet 轨道挤压到极窄；<br>2. 轨道平铺显示 `Element.Prop`，多控件动画时缺乏层级组织，且不支持框选多关键帧与时间轴缩放。 | 1. **可收起曲线抽屉**：默认收起右侧 `Easing Curve`（或仅在选中关键帧并开启 `[📈 Curve]` 开关时展开 `210px` 曲线侧栏 / 悬浮气泡），将 100% 宽度释放给时间轴；<br>2. **层级化专业 Dope Sheet**：按目标控件 `▾ #BoostButton` 聚合其下属性轨道；解耦顶栏标尺拨帧与轨道区 **Marquee 框选多关键帧**，补齐 `Ctrl+滚轮` 时间缩放与 `Ctrl+C/V` 关键帧复制粘贴。 |
| **XAML-ANIM-03** | **P2** | [XamlHierarchyAndStatesPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlHierarchyAndStatesPane.rs#L767-L1355)<br>[XamlVsmAndStoryboardCodec.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/editors/XamlVsmAndStoryboardCodec.hpp#L194-L213) | `Triggers` 面板仅能构建单条静态属性 Setter，无法无代码串起按钮点击/悬停/ViewModel 布尔切换播放入场动画或受击反馈音效。 | 升级为 **Triggers & Interactions 面板**：在保留 `<Trigger> / <DataTrigger>` 多条 Setter 列表的基础上，新增动作型 Action 选择器（`ControlStoryboardAction: Play / Stop / Pause`、`GoToStateAction`、`PlaySoundAction`），让设计师零脚本完成完整交互反馈闭环。 |

### 3.7 域七：游戏 UI 九宫格、裁剪遮罩、特效卡与矢量锚点（Game UI Styling & Vector）

| 编号 | 优先级 | 源码精确定位 | 现状问题诊断 | 目标设计规范（Noesis 游戏 HUD 生产标准） |
| :--- | :--- | :--- | :--- | :--- |
| **XAML-VFX-01** | **P1** | [XamlInspectorPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlInspectorPane.rs#L4235)<br>[XamlInspectorPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlInspectorPane.rs#L4490-L4506) | 1. `Image` 与带图边框缺少 `9-Slice`（九宫格拉伸边距）可视化导轨与检视器控件，金属/科幻边框拉大即变形；<br>2. 视觉特效仅有一个孤立的 `Glow` 数值条，缺少标准投影、模糊与异形遮罩。 | 1. **9-Slice 可视化切图**：选中 `Image` 或九宫格容器时支持开启画布 4 条橙色九宫格切片导轨直接拖调 `SliceMargins (L,T,R,B)`；<br>2. **Effects & Clipping 卡片**：提供标准 `DropShadow`（颜色/方向/距离/模糊半径/不透明度）与 `Blur` 特效开关，并支持 `ClipToBounds` 与异形 `Clip / OpacityMask`（斜切进度条、圆形雷达遮罩）快捷预设。 |
| **XAML-VFX-02** | **P2** | [CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L1578) | 左侧工具条 `Path` 工具仅提供切角框与六边形两个死模板，选中 `<Path>` 后无法在画布调整顶点位置。 | 当选中 `<Path>` 并切换至 **`Direct Selection (A)`** 工具时，解析 `Data` 几何指令并在画布渲染可拖拽顶点与控制柄，支持直接拉动切角深浅与折线顶点实时回写 `Path.Data`。 |

---

## 四、 UI 如何体现“专业性与易操作性”——五大设计准则

为了彻底褪去“工程原型感”，所有新增与改造 UI 必须严格贯彻以下五条专业工具美学与人体工学准则：

1. **画布视觉绝对主角化（Canvas First, Chrome Quiet）**
   - 工具栏与检视器严守低饱和中性深灰阶（`#131519 ~ #262932`），**高饱和色彩仅留给具有明确语义的微指示器**：录制红（`#E04343`）、选中蓝（`#3794FF`）、数据绑定金（`#D29922`）、动态资源绿（`#3FB950`）、模板青（`#06B6D4`）、动画紫（`#B180D7`）。
   - 画布默认“零杂线”，只有在鼠标靠近、悬停或按住修饰键时才渐进浮现智能参考线、等距胶囊与父容器边界。

2. **真实 XAML 语义与零虚假状态（Semantic Honesty）**
   - **区分“未显式设置（继承/默认值）”与“显式本地赋值”**：未赋值的属性文字使用 `Theme.TextMuted` 浅灰显示真实默认数值（配空心灰方钉 `□`），一旦用户改动立即转为高亮 `Theme.TextPrimary` 白字（配实心白方钉 `■`），设计师扫一眼检视器就知道哪些属性被当前控件覆盖过。
   - 空白面板直接给出优雅的操作入口，绝不塞入假数据、假动画轨道误导判断。

3. **高频动作“单次点击 / 单值直拖”路径最短化（1-Gesture Ergonomics）**
   - **1 次点击切画笔**：三色块并排直览取代下拉框翻找；
   - **1 次拖拽改四边**：`Margin / Padding / CornerRadius` 默认单值联动拖改，仅需不对称边距时点 `[⊞]` 展开四边；
   - **画布就地操作**：锚点锁链钉直接点在选中框四边、Grid 行列模式锁直接点在标尺胶囊上、文本双击画布原地编辑，减少视线在画布与右侧检视器之间长距离往返。

4. **小屏（`1440×860`）零挤压弹性空间预算**
   - 合并冗余横幅（将 `26px` 孤立模板横幅合入顶栏弹性面包屑），曲线面板按需折叠，确保在 `1440×860` 笔记本单屏下：中央画板可视区 `>= 720px` 宽、底部关键帧时间轴轨道区 `>= 520px` 宽、无任何文字重叠或 `Auto` 挤压截断。

5. **无损源码契约与焦点边界神圣不可侵犯（Clean XAML & Focus Respect）**
   - 设计器辅助信息一律走 `d:*`（`mc:Ignorable="d"`），保证保存出来的 `.xaml` 干净得如同资深手写代码；
   - 双栏 `Split` 编辑时，敲代码不丢本地 Undo 栈，点画布不抢代码输入焦点。

---

## 五、 四波次分步实施路线图（Phased Implementation Plan）

```mermaid
flowchart LR
    W1["Wave 1: 诚实语义、d:* 隔离与画布/顶栏降噪 (P0)"] --> W2["Wave 2: 专业检视器 3.0 与画布锚点/Transform 手感 (P0/P1)"]
    W2 --> W3["Wave 3: 模板三支柱、UserControl 组件化与 Design Tokens (P1)"]
    W3 --> W4["Wave 4: 正交 VSM、宽幅时间轴、9-Slice/遮罩与全套 E2E 门禁 (P1/P2)"]
```

### Wave 1：状态诚实性修复、`d:*` 设计期无损隔离与顶栏/画布视觉降噪（P0 最高优地基）
- **覆盖台账**：`XAML-INT-01` ~ `04`、`XAML-ART-01`、`XAML-CHR-01` ~ `03`
- **核心落地内容**：
  1. 移除 `InitDefaultStoryboardTracks` 假轨道与空目标通配污染，实现诚实空状态时间轴；根除 `Opacity / Glow / Spacing / StrokeThickness` 的伪 `Auto` 显示，恢复真实默认值与浅灰未设态。
  2. 将大纲眼睛与锁定全面迁移至无损 `d:IsHidden` / `d:IsLocked`（自动维护 `xmlns:d` 与 `mc:Ignorable="d"` 并在 `BuildDesignTimePreviewXaml` 中生效），补齐大纲行「绑定 / 模板下钻」微标。
  3. 解除顶栏面包屑 `96px` 限宽并融合孤立作用域横幅；重命名消除双 `"Design"` 冲突（改为 `[▶ Interactive]` 与 `[Canvas | Split ▾ | XAML]`）并修复滑块压字；画布切换为悬停/选中渐进式线框与柔和点阵底纹；修复 Split 代码区焦点保护与行内色块预览。
- **阶段验收门禁**：CTest 现有单元测试全绿 + 新增单测验证 `d:IsHidden` 不破坏 `{Binding}`、无动画文档零紫色误报及 `1440×860` 顶栏零截断。

### Wave 2：检视器 3.0 微交互重构 + 画布四边锚点钉、Grid 尺与双模 Transform（P0/P1 核心手感）
- **覆盖台账**：`XAML-ART-02` ~ `05`、`XAML-INSP-01` ~ `04`
- **核心落地内容**：
  1. 右侧 Inspector 升级：上线「`Background / Border / Foreground` 三色块并排切换条」、`Margin / Padding / CornerRadius / BorderThickness` 的 **`[🔗 单值 ⇄ ⊞ 四边]`** 联动控件、补齐 `MinHeight / MaxHeight`、全新 **2D Transform + 九宫格枢轴点卡片**，以及支持 `ElementName` 画布吸管 / `RelativeSource` / `Converter` 的 **Binding Builder 2.0**。
  2. 画布直接操纵升级：实装选中框四边可点击 **On-Canvas Anchor Pin Stubs**、独立 **`Transform Tool (E)`**（录制态默认写 `RenderTransform`）、`22px` 加宽带 `★ / 🔒 / ↔` 图标与剪刀切分线的 **Grid Rails**，以及直接拖拽画板边缘连续缩放测试响应式自适应（回写 `d:DesignWidth/Height`）。
- **阶段验收门禁**：`authoring_controllers_tests` + `editorkit_workbench_tests` 覆盖画布锚点切换、RenderTransform 录制隔离与响应式画板缩放。

### Wave 3：三大模板复用支柱、UserControl 组件提取与可交互 Design Tokens（P1 规模化生产）
- **覆盖台账**：`XAML-TPL-01` ~ `03`
- **核心落地内容**：
  1. 打通 `ItemsControl / ListBox / ComboBox` 的 **`ItemTemplate (DataTemplate)` + `ItemsPanel` + 多条集合假数据自动渲染**孤立下钻工作流。
  2. 实装 **`Make Into UserControl...`**，支持将选中复合节点一键抽离为独立 `.xaml` 组件、自动替换为组件标签并同步进组件库面板。
  3. 升级 `Resources` 为分组可交互 **Design Tokens 面板**（内联调色全局实时刷新、引用计数、直接拖 `Style/Brush` 上画布控件赋值）与顶栏 **`[🎨 Theme ▾]` 多主题字典实时切换预览**。
- **阶段验收门禁**：新增模板与资源集成测试验证 `DataTemplate` 下钻回退、`UserControl` 无损提取及跨字典主题切换。

### Wave 4：正交分组 VSM、无代码交互行为、宽幅时间轴与 9-Slice/遮罩/路径编辑（P1/P2 完备表现力）
- **覆盖台账**：`XAML-ANIM-01` ~ `03`、`XAML-VFX-01` ~ `02` 及全量双语 E2E 门禁
- **核心落地内容**：
  1. 重构 VSM 为含 **`Base` 基态**的可折叠 `VisualStateGroup` 树（支持跨组正交叠加预览与特定状态对过渡时长）；折叠抽屉式贝塞尔曲线释放宽幅层级化 Dope Sheet（支持框选多关键帧、`Ctrl+滚轮` 时间缩放、复制粘贴）；`Triggers` 扩充 `PlayStoryboard / GoToState / PlaySound` 无代码交互动作。
  2. 实装游戏 UI **`9-Slice` 九宫格画布导轨编辑**、**`DropShadow / Blur` 特效与 `Clip / OpacityMask` 裁剪容器**，以及 `Direct Selection (A)` 下的 **`Path` 顶点直接拖拽编辑**。
  3. 同步完善 `ui/Language-en.xaml` 与 `ui/Language-zh.xaml` 中英双语专业术语词条（自动镜像回退键保证多语门禁兼容），跑通全套 CTest 与 Unified Workbench E2E 验收套件。
