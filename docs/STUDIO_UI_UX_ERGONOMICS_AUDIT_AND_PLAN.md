# AeroStudio 专业游戏引擎级 UI 与交互操作深度审查报告及演进蓝图

- **审查对象**：`AeroStudio` 自举工作台（`ui/StudioShell.xaml`、`ui/StudioShell.rs`、`ui/shell/*.rs`、`packages/Aero.UI.Workbench`、`src/editor/bindings/*`、`src/editor/core/*`）
- **对标基准**：**Unreal Engine 5.5**（空间效率、`Ctrl+Space` 资源抽屉、视口飞行/Shift 拖轴克隆、节点图拉线搜索）、**Unity 6**（Inspector 组件与引用槽操作、Play Mode 染色安全感、Console/Ping 联动）、**Godot 4.4**（清爽大纲创建流、`Local/Remote` 树、轻量直觉交互）、**Blend / Rive / Figma**（XAML 视觉状态机、骨骼时间轴 Dope Sheet 框选与 Space 抓手平移）
- **前序基线**：已完成 [STUDIO_2D_WORKFLOW_AUDIT_AND_OPTIMIZATION_REPORT.md](file:///c:/Projects/AeroStudio/docs/STUDIO_2D_WORKFLOW_AUDIT_AND_OPTIMIZATION_REPORT.md)（26 项功能闭环）与 [STUDIO_3D_WORKFLOW_AUDIT_AND_OPTIMIZATION_REPORT.md](file:///c:/Projects/AeroStudio/docs/STUDIO_3D_WORKFLOW_AUDIT_AND_OPTIMIZATION_REPORT.md)（24 项功能闭环）
- **本轮定位**：从“功能跑通”迈向**“工业级肌肉记忆手感、零误触焦点隔离、高信噪比视觉层级与高频微交互效率”**
- **本地化策略**：聚焦英文（`ui/Language-en.xaml`）与简体中文（`ui/Language-zh.xaml`）双语精修与 `1440×860` 零重叠验收（对历史四语 E2E 门禁采用脚本自动镜像英文回退键，零人工负担保持 CTest/E2E 100% 兼容）

---

## 一、 设计对齐决议总表（Design Alignment Ledger）

通过穿透式代码审查与逐项设计决策对齐，敲定以下 7 项核心演进决议：

| 编号 | 决策域 | 敲定方案 |
| :--- | :--- | :--- |
| **D1** | **审查范围与交付形态** | 覆盖全局壳层/快捷键焦点、2D/3D 视口与 Gizmo 手感、Outliner 与 Inspector 微交互、停靠布局与资源抽屉、节点图/时间轴/XAML 子编辑器、视觉层级与反馈系统六大域；先输出本审查报告与四波次施工计划，确认后分批落地。 |
| **D2** | **焦点分层与撤销/保存隔离** | 严格隔离文本/代码输入焦点与全局场景事务总线：`TextBox` 与 `CodeEditorView` 维护独立本地文本 Undo/Redo 栈（按词元合并连续输入），输入焦点激活时 `Ctrl+Z/Y/X/C/V/A` 绝不误触背后场景撤销；`Ctrl+S` 仅保存并热重载/同步当前激活文档，`Ctrl+Shift+S` 全局保存，补齐 `Ctrl+W` 关闭当前标签与 `Ctrl+Tab` 切换标签。 |
| **D3** | **Editor Preferences 独立拆分** | 新建独立个人级《Editor Preferences》（`Ctrl+,`），与随 Git 提交的团队级《Project Settings》（`project.aeroproj`）彻底解耦；集中承载 4 套内置主题、中英语言切换、PIE 染色强度、自动保存间隔、默认视口飞行速度，以及基于 `KeybindingRegistry` 的可视化快捷键搜索、按键录制改键与冲突高亮。 |
| **D4** | **视口真三维 Gizmo 与修饰键** | 废除屏幕 `totalDx` 乘固定系数的简化映射，升级为相机 `ViewProj` 射线-轴线/平面求交（彻底根治绕背镜头拖拽反向及 `Local` 局部轴失真）与绕屏幕投影枢轴角度旋转；对齐行业肌肉记忆：**`Shift+拖拽 Gizmo` 原地克隆并移动实体**、**按住 `Ctrl` 临时反转吸附状态**、**按住 `V` 表面射线吸附**、**拖拽中途按 `Esc` 或右键无痕取消还原**，补齐 `RMB+滚轮` 动态调速提示。 |
| **D5** | **检视器引用槽与微交互** | `PropertyGrid` 新增一等公民 `entity_ref` 实体引用槽（支持从 Outliner 直接拖拽实体赋值、弹窗搜索、视口吸管拾取与单击反向高亮定位）；废除写死的 `94px` 属性名列宽，升级为可拖拽比例分割条（默认约 `38%`）；补齐 `Vector2Field`/`Vector3Field` 的 `Tab`/`Shift+Tab` 跨轴连跳、`asset` 槽单击 Ping 定位/双击打开、属性行右键菜单（重置/复制值/粘贴值/复制属性路径），并在 Outliner 搜索栏旁暴露类型筛选漏斗与 `Alt+点击` 递归展开折叠。 |
| **D6** | **空间效率与 `Ctrl+Space` 抽屉** | 引入 UE5 标志性 **`Ctrl+Space` 底部悬浮大尺寸 Content Drawer**（非代码补全焦点下呼出，拖资产入视口/检视器自动收起，支持一键 Pin 固定回停靠区）；资源面板补齐 `★ Favorites` 常用目录收藏、右键 `Show in Explorer` 与 `Ctrl+滚轮` 缩略图缩放；文档标签栏支持水平拖拽重排、右侧溢出菜单 `[▾]`，并支持保存/删除多个命名布局预设。 |
| **D7** | **创作子编辑器与视觉减法** | 节点图（`.agraph` 与状态机）拖线至空白处松手自动弹出兼容引脚过滤搜索框并建点连线，补齐 `Alt+点击` 断线、`Ctrl+D` 复制与 `F` 聚焦；时间轴分离「顶栏标尺拨帧」与「轨道区框选多轨关键帧（Marquee）」，补齐 `Ctrl+滚轮` 缩放时间轴、关键帧复制粘贴删除及 `,`/`.` 单帧步进；XAML/Motion 画布统一支持 `Space+左键` 抓手平移与 VSM「瞬时终态 / 播放过渡」开关；清理 `Entity` 菜单重复项，收敛 Outliner 顶栏为 `[+ Add ▾]`，精简顶栏语言框为紧凑 `🌐` 徽章，落地右下角非阻塞 Toast 通知栈与 PIE 状态染色。 |

---

## 二、 与主流专业游戏引擎横向对标矩阵

### 2.1 必须保留并放大的现有优势（Verified Strengths）
在源码走查中，`AeroStudio` 已经具备多项优于同类自研编辑器的扎实设计，改造中须严守不退化：
1. **零位移 PIE 舞台切换**：[DocumentStagePane.rs](file:///c:/Projects/AeroStudio/ui/shell/DocumentStagePane.rs#L299-L325) 采用 `0px` 跳变的 `_pieStageBorderOverlay` 与顶部悬浮胶囊，避免了传统编辑器进入 Play 模式时因插入横幅导致视口画面上下跳动。
2. **下钻面包屑与实时底图（Live Backdrop）**：从 3D/2D 场景实体一键下钻进入 `.xaml` / `.amob` 并在真实关卡渲染底图上所见即所得排布 UI，超越 Unity UGUI 与 Godot Control 的割裂编辑体验。
3. **已有底座完善度高**：Outliner 行级悬停显隐/锁定按钮与兄弟节点上下插入线（[OutlinerPane.rs](file:///c:/Projects/AeroStudio/ui/shell/OutlinerPane.rs#L620-L683)、[StudioShell.rs](file:///c:/Projects/AeroStudio/ui/StudioShell.rs#L3514-L3546)）、组件卡片折叠与复制/粘贴/重置菜单（[WorkbenchAndEditors.rs](file:///c:/Projects/AeroStudio/packages/Aero.UI.Workbench/src/WorkbenchAndEditors.rs#L7863-L7896)）、控制台连续重复日志折叠与报错点击跳行（[ConsoleProfilerDebuggerPane.rs](file:///c:/Projects/AeroStudio/ui/shell/ConsoleProfilerDebuggerPane.rs#L555-L626)）均已就位。

### 2.2 核心体验差距矩阵

| 交互维度 | UE5.5 / Unity 6 / Godot 4.4 行业标杆 | AeroStudio 当前实现现状 | 体验痛点等级 |
| :--- | :--- | :--- | :--- |
| **焦点与 `Ctrl+Z` 撤销边界** | 输入框/脚本编辑器独立维护文本撤销栈，绝不污染场景事务栈 | `PreviewKeyDown` 无视 `IsTextInputFocused()` 强行触发场景级 `undo`；`CodeEditorView` 无本地撤销栈 | **P0 致命误操作** |
| **`Ctrl+S` / `Ctrl+W` 标签快捷键** | `Ctrl+S` 存当前文档，`Ctrl+Shift+S` 全存，`Ctrl+W` 关当前标签 | `Ctrl+S` 写死调 `RequestSaveAll()`；菜单标出 `Ctrl+W` 但实际未绑定按键 | **P0 高频断路** |
| **3D Gizmo 空间几何与修饰键** | 相机射线投射轴/平面；`Shift+拖轴` 克隆；`Ctrl` 临时反转吸附；`Esc`/右键取消 | 屏幕 `dx` 硬乘系数（绕背镜头拖轴反向、无视 Local 朝向）；`Shift` 写死 `Y=0`；中途无法取消 | **P0 核心手感** |
| **Inspector 实体引用赋值** | 从 Hierarchy 直接拖物体进槽位 / 吸管拾取 / 列表搜索 / 单击定位 | 无 `entity_ref` 控件，DnD 拒收 `entity`，`FollowTargetId` 等需人工查填整数 ID | **P0 工作流断层** |
| **PropertyGrid 列宽与键盘流** | 属性名/值列宽可拖拽分割；`Vec3` 支持 `Tab` 连跳；右键复制/重置单属性 | 属性名列写死 `94px` 严重截断；`Vec3` 无 `Tab` 连跳；`asset` 槽无单击 Ping | **P1 高频摩擦** |
| **个人偏好与快捷键改键** | 独立 `Editor Preferences`，支持全量快捷键搜索、按键录制与冲突提示 | 仅有团队级 `Project Settings`；`KeybindingRegistry` 底层支持改键但无前端 UI | **P1 专业完备度** |
| **小屏空间效率与资源抽屉** | UE5 `Ctrl+Space` 呼出大尺寸悬浮资源抽屉，拖入场景自动收起；收藏夹 | 固定占死底部/左侧停靠区；无常用文件夹收藏与 `Show in Explorer` | **P1 空间效率** |
| **节点图拉线与时间轴框选** | 拉线松空白处弹上下文节点搜索并自动连线；时间轴轨道区框选多关键帧 | 拉线松空白处直接消失；轨道区点击强制变拨帧导致无法框选多轨关键帧 | **P1 创作效率** |
| **菜单/工具栏信噪比与反馈** | 菜单无重复分类；大纲单一 `[+ Add ▾]`；右下角非阻塞 Toast + PIE 染色 | `Entity` 菜单顶层与子菜单重复；Outliner 平铺 6 图标；反馈仅写 22px 灰字状态栏 | **P1 视觉品质** |

---

## 三、 全量 UI 与操作问题审查台账（源码级定位，共 20 项）

> [!IMPORTANT]
> 以下每一项问题均已在当前工作区源码中核实定位，后续 Wave 1–4 严格按编号闭环与回归验证。

### 3.1 域一：全局壳层、焦点隔离、快捷键与偏好中心（Shell, Focus & Preferences）

| 编号 | 优先级 | 源码精确定位 | 现状问题诊断 | 目标交互规范（UE5 / Unity / VS Code 标准） |
| :--- | :--- | :--- | :--- | :--- |
| **UX-SHELL-01** | **P0** | [StudioShell.rs](file:///c:/Projects/AeroStudio/ui/StudioShell.rs#L2260-L2287)<br>[WorkbenchAndEditors.rs](file:///c:/Projects/AeroStudio/packages/Aero.UI.Workbench/src/WorkbenchAndEditors.rs#L6798-L6854) | `OnShellPreviewKeyDown` 在 `IsTextInputFocused() == true` 分支内依然拦截 `Ctrl+Z` / `Ctrl+Y` 派发全局 `"undo"` / `"redo"`；且 `CodeEditorView` 未实现本地编辑历史栈，在搜索框、重命名框或 `.rs`/`.xaml` 代码区按撤销会意外篡改背后的场景实体。 | 1. 为 `CodeEditorView` 与编辑态 `TextBox` 补齐词元合并式本地 Undo/Redo 栈；<br>2. 当 `IsTextInputFocused()` 为真时，`PreviewKeyDown` 放行 `Ctrl+Z/Y/X/C/V/A` 给焦点文本控件自处理，彻底阻断向场景 `EditorTransactionBus` 穿透。 |
| **UX-SHELL-02** | **P0** | [StudioShell.rs](file:///c:/Projects/AeroStudio/ui/StudioShell.rs#L2277-L2281)<br>[DocumentStagePane.rs](file:///c:/Projects/AeroStudio/ui/shell/DocumentStagePane.rs#L518) | `Ctrl+S` 在 `PreviewKeyDown` 两处均被硬编码调用 `RequestSaveAll()`，忽略 `Shift` 修饰键，抢占了单文档保存与热重载；标签右键菜单虽标注 `"Ctrl+W"`，但键盘路由未绑定 `Ctrl+W` 与 `Ctrl+Tab`。 | 1. `Ctrl+S` 严格绑定 `RequestSaveActiveDocument()`（脚本触发保存+热重载，XAML 触发保存+同步）；<br>2. `Ctrl+Shift+S` 绑定 `RequestSaveAll()`；<br>3. 补齐 `Ctrl+W` 关闭当前激活文档标签（含脏文档弹窗保护）与 `Ctrl+Tab` / `Ctrl+Shift+Tab` 切换文档标签。 |
| **UX-SHELL-03** | **P1** | [ShellMenusAndModals.rs](file:///c:/Projects/AeroStudio/ui/shell/ShellMenusAndModals.rs#L394-L408)<br>[KeybindingRegistry.cpp](file:///c:/Projects/AeroStudio/src/editor/core/KeybindingRegistry.cpp#L261-L459)<br>[AutoSaveService.hpp](file:///c:/Projects/AeroStudio/include/aero_studio/core/AutoSaveService.hpp#L13-L17) | 缺少用户级《Editor Preferences》窗口；底层已完善的 4 套主题、`AutoSaveConfig` 与 `KeybindingRegistry`（自定义改键、冲突检测、JSON 存取）缺乏统一配置界面。 | 新增 `Edit -> Editor Preferences... (Ctrl+,)` 模态窗（左侧分类导航：`General & Appearance`、`Viewport & Gizmos`、`Auto-Save`、`Keybindings`），支持按键搜索、点击录制新组合键、实时冲突告警、一键恢复预设（`Unity/UE` / `Godot` / `Blender`），配置持久化至本机用户配置目录而非 `.aeroproj`。 |

### 3.2 域二：2D/3D 视口导航与 Gizmo 操纵手感（Viewport & Gizmo Ergonomics）

| 编号 | 优先级 | 源码精确定位 | 现状问题诊断 | 目标交互规范（UE5 / Unity / Blender 标准） |
| :--- | :--- | :--- | :--- | :--- |
| **UX-VP-01** | **P0** | [SessionViewport.cpp](file:///c:/Projects/AeroStudio/src/editor/bindings/SessionViewport.cpp#L2265-L2284) | 3D 平移直接令 `delta.x = totalDx * worldSpan`、`delta.z = (totalDx - totalDy) * worldSpan`，未结合相机朝向与局部坐标系做三维射线求交：相机绕到物体背面（朝 `+Z` 看）时往右拖红轴物体反而往左跑，且切换 `Local` 空间后仍沿世界轴移动。 | 引入标准 3D Gizmo 几何求交：单轴拖拽计算鼠标射线与过枢轴世界/局部轴线的最近点参数 $t$；双轴平面（`XY`/`XZ`/`YZ`）与屏幕中心手柄计算射线-平面交点差值，确保任意镜头角度与 `World/Local` 模式下手柄1:1跟手。 |
| **UX-VP-02** | **P0** | [SessionViewport.cpp](file:///c:/Projects/AeroStudio/src/editor/bindings/SessionViewport.cpp#L2023)<br>[SessionViewport.cpp](file:///c:/Projects/AeroStudio/src/editor/bindings/SessionViewport.cpp#L2299-L2336) | `L2023` 围绕固定屏幕中心 `(0.5, 0.5)` 算了 `gizmoDragStartAngleRad_` 却从未使用，`L2300` 直接用 `(totalDx - totalDy) * 240.0f` 线性算角度，绕轴弧形拖动时手感生硬且方向易反。 | 将 `gizmoDragStartPivot_` 投射至屏幕坐标 $(p_x, p_y)$，正对旋转轴时按鼠标绕 $(p_x, p_y)$ 的极角增量 $\Delta\theta = \operatorname{atan2}$ 计算旋转角（自动结合视线与旋转轴点积修正顺逆时针符号），侧视掠射角平滑退化为切向投影增量。 |
| **UX-VP-03** | **P1** | [SessionViewport.cpp](file:///c:/Projects/AeroStudio/src/editor/bindings/SessionViewport.cpp#L2198-L2199)<br>[SessionViewport.cpp](file:///c:/Projects/AeroStudio/src/editor/bindings/SessionViewport.cpp#L2288) | `Shift` 被写死为 `cur.position.y = 0.0f`（既非真实表面求交，又霸占了 `Shift` 修饰键）；`Ctrl` 仅能单向开启吸附（当吸附常开时按 `Ctrl` 无法临时关闭微调）。 | 1. **`Shift + 左键拖拽 Gizmo`**：按下拖拽越过死区时自动克隆当前选中实体集并拖动新副本，单步合并入撤销栈（UE5 搭关卡最高频神技）；<br>2. **`Ctrl` 按住**：实时反转吸附开关 `effSnap = (gizmoSnapEnabled_ != ctrlHeld)`；<br>3. **`V` 键按住或开启表面吸附**：拖动平移时对下方非自身碰撞体/地面执行真实向下射线贴合。 |
| **UX-VP-04** | **P1** | [SessionViewport.cpp](file:///c:/Projects/AeroStudio/src/editor/bindings/SessionViewport.cpp#L1871-L1884)<br>[StudioShell.rs](file:///c:/Projects/AeroStudio/ui/StudioShell.rs#L2225-L2230) | Gizmo 拖拽途中按 `Esc` 或点击鼠标右键无法中止本次变换；右键漫游时滚轮调速缺少直观 HUD 速率数值气泡提示。 | 1. `gizmoDragActive_` 期间按 `Esc` 或点击右键立即回滚至 `gizmoDragStartTransforms_`（若为 `Shift` 克隆拖拽则同步销毁临时克隆体），不产生垃圾 Undo 记录；<br>2. `RMB + Wheel` 调整 `flySpeed_` 时在视口右上/顶部弹出自动渐隐速率徽章（如 `Fly Speed: 12.0 m/s`）。 |

### 3.3 域三：Inspector 检视器微交互与 Outliner 大纲联动（Inspector & Outliner Micro-UX）

| 编号 | 优先级 | 源码精确定位 | 现状问题诊断 | 目标交互规范（Unity 6 / UE5 Details 标准） |
| :--- | :--- | :--- | :--- | :--- |
| **UX-INSP-01** | **P0** | [WorkbenchAndEditors.rs](file:///c:/Projects/AeroStudio/packages/Aero.UI.Workbench/src/WorkbenchAndEditors.rs#L8012-L8380)<br>[StudioShell.rs](file:///c:/Projects/AeroStudio/ui/StudioShell.rs#L3470-L3493)<br>[SchemaDocumentHost.cpp](file:///c:/Projects/AeroStudio/src/editor/bridge/SchemaDocumentHost.cpp) | `PropertyGrid` 无 `entity_ref` 控件类型，且全局拖拽命中的检视器分支仅接收 `_dndKind == "asset"`，导致 `CameraComponent.FollowTargetId` 等跨实体引用属性只能手敲裸整数 ID。 | 1. 在 `PropertyGrid` 新增 `tk == "entity_ref"` 复合槽：`[图标 + 实体名 (#ID) / None] [列表选择] [视口吸管] [× 清空]`；<br>2. 打通从 Outliner 拖实体直接放入 `entity_ref` 槽位；<br>3. 单击已绑定槽位在 Outliner 高亮闪烁定位该实体（Ping）。 |
| **UX-INSP-02** | **P1** | [WorkbenchAndEditors.rs](file:///c:/Projects/AeroStudio/packages/Aero.UI.Workbench/src/WorkbenchAndEditors.rs#L7994-L8006) | 每行 `RowGrid` 列宽写死为 `"94,*,Auto"`，在 `280px~420px` 检视器宽度下大量属性名（如 `PositionSmoothing`、`BloomIntensity`）被硬截断且无法拖宽。 | 在 `PropertyGrid` 引入统一共享属性名列宽比例（默认 `0.38`，最小 `90px`，最大 `220px`），并在行间分割线支持鼠标左右拖拽同步缩放所有属性行的标签列宽，悬浮完整显示属性名与底层字段说明 Tooltip。 |
| **UX-INSP-03** | **P1** | [WorkbenchAndEditors.rs](file:///c:/Projects/AeroStudio/packages/Aero.UI.Workbench/src/WorkbenchAndEditors.rs#L302-L335)<br>[WorkbenchAndEditors.rs](file:///c:/Projects/AeroStudio/packages/Aero.UI.Workbench/src/WorkbenchAndEditors.rs#L742-L895) | 在 `Vector2Field` / `Vector3Field` 内联编辑 `X` 后按 `Tab` 不会跳向 `Y` -> `Z`，需要反复伸手点鼠标。 | 在 `NumericScrubber` 内联输入框拦截 `Tab` / `Shift+Tab`，自动提交当前分量并聚焦激活同行下一/上一分量（`X <-> Y <-> Z`）的内联全选编辑态。 |
| **UX-INSP-04** | **P1** | [WorkbenchAndEditors.rs](file:///c:/Projects/AeroStudio/packages/Aero.UI.Workbench/src/WorkbenchAndEditors.rs#L8208-L8358) | `asset` 属性槽只读态单击无定位反馈；单行属性缺少右键快捷菜单。 | 1. `asset` 槽左侧新增类型微缩图标徽章：单击在 Content Drawer 自动展开目录并高亮定位该资产（Ping），双击直接在舞台打开编辑；<br>2. 所有属性行标签区支持右键菜单：`Reset to Default`、`Copy Value`、`Paste Value`、`Copy Property Path`。 |
| **UX-INSP-05** | **P2** | [OutlinerPane.rs](file:///c:/Projects/AeroStudio/ui/shell/OutlinerPane.rs#L46-L61)<br>[OutlinerPane.rs](file:///c:/Projects/AeroStudio/ui/shell/OutlinerPane.rs#L369-L402)<br>[OutlinerPane.rs](file:///c:/Projects/AeroStudio/ui/shell/OutlinerPane.rs#L693-L698) | `OutlinerRowMatchesFilter` 已支持 `t:`/`c:`/`p:`/`s:` 过滤但界面零提示；展开箭头不支持按住 `Alt` 递归展开/折叠整棵子树。 | 1. 搜索框右侧增设紧凑 `[漏斗 ▾]` 按钮，一键切换 `All / Meshes & Sprites (t:render) / Lights (t:light) / Cameras (t:camera) / UI (t:ui) / Prefabs (p:) / Scripts (s:)`；<br>2. 支持 `Alt + 点击展开箭头`（及顶栏一键折叠按钮）递归展开/收起全部后代节点。 |

### 3.4 域四：空间效率、`Ctrl+Space` 资源抽屉与多标签布局（Docking, Content Drawer & Tabs）

| 编号 | 优先级 | 源码精确定位 | 现状问题诊断 | 目标交互规范（UE5 / JetBrains / VS Code 标准） |
| :--- | :--- | :--- | :--- | :--- |
| **UX-DOCK-01** | **P1** | [StudioShell.rs](file:///c:/Projects/AeroStudio/ui/StudioShell.rs#L2154-L2255)<br>[ContentDrawerPane.rs](file:///c:/Projects/AeroStudio/ui/shell/ContentDrawerPane.rs#L52-L86) | 在 `1440×860` 单屏笔记本分辨率下，常驻底部/左侧资源面板压缩了中央舞台纵向空间，缺乏随用随呼的抽屉形态。 | 新增 UE5 同款 **`Ctrl+Space` 呼出底部悬浮大尺寸 Content Drawer**（当焦点不在 `CodeEditorView` 时触发，状态栏左下角同步提供 `[Content Drawer ^]` 按钮）：支持将资产直接拖向背后的视口或 Inspector（开始跨面板拖拽即自动半透明退避并在落点松手后收起），右上角带 `[Dock in Layout]` 切换回常驻停靠。 |
| **UX-DOCK-02** | **P1** | [ContentDrawerPane.rs](file:///c:/Projects/AeroStudio/ui/shell/ContentDrawerPane.rs#L820-L950) | 文件夹树无置顶收藏夹；资产/目录右键菜单缺少在系统文件管理器中定位；网格缩略图不支持 `Ctrl+滚轮` 快速缩放。 | 1. 目录树顶部增加可折叠 `★ Favorites` 收藏区（文件夹右键 `Add to Favorites`）；<br>2. 右键菜单补齐 `Show in Explorer`（调用系统选中该文件/目录）；<br>3. 资产列表/网格区支持 `Ctrl + MouseWheel` 在 `48px ~ 128px` 间平滑缩放图标尺寸。 |
| **UX-DOCK-03** | **P1** | [DocumentStagePane.rs](file:///c:/Projects/AeroStudio/ui/shell/DocumentStagePane.rs#L140-L160)<br>[DocumentStagePane.rs](file:///c:/Projects/AeroStudio/ui/shell/DocumentStagePane.rs#L586-L720) | 文档标签栏仅能左右滚轮/滚动条查看，不支持鼠标拖拽调整标签先后顺序，多开标签时右侧无一键总览列表。 | 1. 支持 `DocumentTabStrip` 标签项水平拖拽重排顺序并显示插入竖线；<br>2. 在 `[+]` 新建按钮旁增设 `[▾]` 已打开文档下拉总览（高亮脏状态圆点，支持一键跳转或 `Close All Saved`）。 |
| **UX-DOCK-04** | **P2** | [ShellMenusAndModals.rs](file:///c:/Projects/AeroStudio/ui/shell/ShellMenusAndModals.rs#L526-L560) | `Window -> Save Layout` 仅能覆盖单一匿名布局，无法按个人习惯保存多套命名工作区。 | 在 `Window -> Layout Presets` 子菜单底部新增 `Save Current Layout As...`（轻量内联输入命名）与自定义布局列表项及删除入口，持久化至本地用户配置。 |

### 3.5 域五：可视化节点图、动画/Sequencer 时间轴与 XAML 画布（Authoring Sub-Editors）

| 编号 | 优先级 | 源码精确定位 | 现状问题诊断 | 目标交互规范（UE5 Blueprint / Rive / Figma 标准） |
| :--- | :--- | :--- | :--- | :--- |
| **UX-AUTH-01** | **P1** | [GraphAndSequencerPane.rs](file:///c:/Projects/AeroStudio/ui/shell/GraphAndSequencerPane.rs#L796-L818)<br>[MotionAndAnimationDeckPane.rs](file:///c:/Projects/AeroStudio/ui/shell/MotionAndAnimationDeckPane.rs#L3051-L3077) | `.agraph` 与状态机从引脚拉出连线在空白处松手时直接放弃本次拖拽，必须先右键建节点再手动二次连线；缺少快捷断线与画布框选聚焦。 | 1. 引脚拖线在空白画布松手时，立即在落点弹出 `GraphSearchPopup`（自动过滤出方向/类型兼容的节点），回车或点击创建后**自动完成引脚连线**；<br>2. 支持 `Alt + 左键点击引脚` 一键断开该引脚全部连线；<br>3. 补齐 `Ctrl+D` 复制选中节点与 `F` 键缩放聚焦选中节点（无选中则居中全图）。 |
| **UX-AUTH-02** | **P1** | [MotionAndAnimationDeckPane.rs](file:///c:/Projects/AeroStudio/ui/shell/MotionAndAnimationDeckPane.rs#L3285-L3430) | 时间轴 Dope Sheet 在 `ly > rulerH` 轨道空白处点击被强制设为 `_aTimelineScrubbing = true`，导致无法拖拽矩形框选多条轨道上的关键帧，且时间区间固定铺满无法缩放局部细节。 | 1. **职责解耦**：顶部标尺区（`ly <= rulerH`）或 `Alt+左键` 负责顺滑拨动播放头；轨道主体区空白处拖拽激活 **Marquee 半透明框选多轨关键帧**（支持整体拖拽平移、按 `Delete` 批量删除、`Ctrl+C / Ctrl+V` 在当前播放头处粘贴）；<br>2. 新增 `Ctrl + 滚轮` 以鼠标时间点为中心缩放可见时间窗、`MMB` 左右平移时间窗，以及 `,` / `.` 前后单帧步进。 |
| **UX-AUTH-03** | **P2** | [CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs#L838-L920)<br>[XamlHierarchyAndStatesPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlHierarchyAndStatesPane.rs) | UI/动效设计师习惯按住 `Space + 左键` 平移画布（Figma/PS/Rive 肌肉记忆），当前仅支持中键/右键平移；VSM 切换状态始终跑过渡动画，静态校对终态需等待。 | 1. 在 XAML Stage 与 Motion Stage 统一支持按住 `Space` 切换抓手光标并左键拖拽平移画布；<br>2. 在 XAML VSM 面板标题栏增加紧凑 `[⚡ Snap | ▶ Play]` 切换按钮，开启 `Snap` 时点击状态瞬间跳至 `100%` 终态样式。 |

### 3.6 域六：视觉层级减法、工具栏去重与全局 Toast / PIE 状态反馈（Visual Polish & Feedback）

| 编号 | 优先级 | 源码精确定位 | 现状问题诊断 | 目标交互规范（高信噪比现代工业 UI 标准） |
| :--- | :--- | :--- | :--- | :--- |
| **UX-VIS-01** | **P1** | [ShellMenusAndModals.rs](file:///c:/Projects/AeroStudio/ui/shell/ShellMenusAndModals.rs#L422-L425)<br>[OutlinerPane.rs](file:///c:/Projects/AeroStudio/ui/shell/OutlinerPane.rs#L15-L32)<br>[StudioShell.xaml](file:///c:/Projects/AeroStudio/ui/StudioShell.xaml#L121-L145) | 1. `Entity` 菜单顶层列出了点光/聚光/环境，紧接着子菜单又重复一遍；<br>2. Outliner 工具栏平铺 6 个高低频混杂按钮；<br>3. 顶栏常驻 `96px` 宽 `LanguageSelector` 挤压主工具栏。 | 1. 清理 `Entity` 菜单重复项，按 `Basic Primitives / Lights & Environment / 2D Actors / 3D Gameplay & UI / Camera & Audio` 清晰分组；<br>2. Outliner 顶栏收敛为 **`[+ Add ▾]` 主按钮 + `[全部折叠]` + `[Local | Remote]`**（保留 `_btnAddCube` 等内部成员引用以免破坏既有自动化脚本）；<br>3. 顶栏语言框精简为紧凑 `[🌐 EN/中文 ▾]` 胶囊并新增 `[⚙]` 打开 `Editor Preferences`。 |
| **UX-VIS-02** | **P1** | [StudioShell.xaml](file:///c:/Projects/AeroStudio/ui/StudioShell.xaml#L152-L168)<br>[StudioShell.rs](file:///c:/Projects/AeroStudio/ui/StudioShell.rs#L1288-L1350) | 保存成功、脚本热重载、NavMesh 烘焙、路径复制等操作仅更新左下角 22px 灰色文字，极易忽略；PIE 运行期间修改属性时，用户缺少“当前处于运行态临时世界 vs 停止后保留”的强视觉警示。 | 1. 在 `StudioShell.xaml` 右下角（状态栏上方 `12px`）新增非阻塞自动淡出 **`ToastOverlayStack`**（最多同时叠放 3 条，带状态色条与图标，点击报错 Toast 直接跳诊断面板）；<br>2. 启用 PIE 时对顶栏 `GlobalHeaderBar` 与 `InspectorIdentityHeader` 施加柔和可配置的 **Play Mode Tint**（运行态琥珀/翠绿微染色 + 检视器顶栏显示 `LIVE PIE · Edits revert on Stop (use Keep Stop to save)` 微徽章）。 |

---

## 四、 架构演进与四波次分步实施路线图（Phased Implementation Plan）

```mermaid
flowchart LR
    W1["Wave 1 (P0 地基与视口手感)"] --> W2["Wave 2 (检视器、大纲与偏好中心)"]
    W2 --> W3["Wave 3 (空间效率、资源抽屉与视觉减法)"]
    W3 --> W4["Wave 4 (创作子编辑器与双语E2E门禁)"]
```

### Wave 1：焦点/撤销/保存边界重构 + 真三维视口 Gizmo 物理手感（P0 最高优）
- **覆盖台账**：`UX-SHELL-01`、`UX-SHELL-02`、`UX-VP-01`、`UX-VP-02`、`UX-VP-03`、`UX-VP-04`
- **关键改动**：
  1. 在 [WorkbenchAndEditors.rs](file:///c:/Projects/AeroStudio/packages/Aero.UI.Workbench/src/WorkbenchAndEditors.rs) 为 `CodeEditorView` 实现轻量词元合并环形 Undo/Redo 栈（`Ctrl+Z` / `Ctrl+Y` / `Ctrl+Shift+Z`），并在 `TextBox` 激活时保护本地编辑撤销；修正 [StudioShell.rs](file:///c:/Projects/AeroStudio/ui/StudioShell.rs) `OnShellPreviewKeyDown` 中的 `Ctrl+Z/Y` 焦点穿透与 `Ctrl+S`（单文档保存热重载）/ `Ctrl+Shift+S`（全存）/ `Ctrl+W`（关标签）/ `Ctrl+Tab`（切标签）。
  2. 在 [SessionViewport.cpp](file:///c:/Projects/AeroStudio/src/editor/bindings/SessionViewport.cpp) 实现基于相机矩阵逆投影的 3D 射线-轴线最近点与射线-平面求交（完整支持 `World` 与实体欧拉旋转后的 `Local` 局部轴）、绕投影枢轴极角旋转、`Shift+拖拽 Gizmo` 克隆实体并单步入栈、`Ctrl` 临时反转吸附、`Esc`/右键中止拖拽无痕回滚，以及 `RMB+滚轮` 飞行速度 HUD 提示。
- **阶段门禁**：编译零警告 + 新增单元测试覆盖背面相机拖拽符号正确性、Shift 克隆单步撤销与代码框本地撤销隔离。

### Wave 2：一等公民 `entity_ref` 引用槽 + PropertyGrid 自适应分割 + Editor Preferences（P0/P1）
- **覆盖台账**：`UX-INSP-01`、`UX-INSP-02`、`UX-INSP-03`、`UX-INSP-04`、`UX-INSP-05`、`UX-SHELL-03`
- **关键改动**：
  1. 在 [SchemaDocumentHost.cpp](file:///c:/Projects/AeroStudio/src/editor/bridge/SchemaDocumentHost.cpp)、[WorkbenchAndEditors.rs](file:///c:/Projects/AeroStudio/packages/Aero.UI.Workbench/src/WorkbenchAndEditors.rs) 与 [InspectorPane.rs](file:///c:/Projects/AeroStudio/ui/shell/InspectorPane.rs) 打通 `entity_ref` 字段描述符与 UI 槽位，放行 Outliner `entity` 拖入赋值、搜索弹窗选择、视口吸管拾取与单击 Ping。
  2. 实现 `PropertyGrid` 可拖拽属性名列宽分割条、`Vector2Field`/`Vector3Field` 的 `Tab`/`Shift+Tab` 跨分量连跳、`asset` 槽单击 Ping/双击打开与属性行右键菜单；补齐 Outliner 类型过滤漏斗与 `Alt+点击` 递归展开。
  3. 在 [ShellMenusAndModals.rs](file:///c:/Projects/AeroStudio/ui/shell/ShellMenusAndModals.rs) 新增独立《Editor Preferences (`Ctrl+,`)》弹窗，接通主题、双语、自动保存、PIE 染色开关及 `KeybindingRegistry` 搜索录制改键与冲突提示。
- **阶段门禁**：`foundation_and_schema_dom_tests` + `editorkit_workbench_tests` 全绿通过。

### Wave 3：`Ctrl+Space` 悬浮资源抽屉 + 多标签/命名布局 + 视觉减法与 Toast/PIE 反馈（P1）
- **覆盖台账**：`UX-DOCK-01`、`UX-DOCK-02`、`UX-DOCK-03`、`UX-DOCK-04`、`UX-VIS-01`、`UX-VIS-02`
- **关键改动**：
  1. 在 [StudioShell.xaml](file:///c:/Projects/AeroStudio/ui/StudioShell.xaml) 与 [ContentDrawerPane.rs](file:///c:/Projects/AeroStudio/ui/shell/ContentDrawerPane.rs) 实现 `Ctrl+Space` 底部滑出式悬浮 Content Drawer（跨面板拖拽自动退避收起 + `Pin` 切换），补齐 `★ Favorites` 收藏目录、`Show in Explorer` 与 `Ctrl+滚轮` 缩略图缩放。
  2. 在 [DocumentStagePane.rs](file:///c:/Projects/AeroStudio/ui/shell/DocumentStagePane.rs) 补齐标签拖拽排序与 `[▾]` 溢出菜单，在 `Window` 菜单补齐命名自定义布局存取。
  3. 清理 `Entity` 菜单重复项，收敛 Outliner `[+ Add ▾]` 顶栏，精简顶栏语言胶囊，上线右下角非阻塞 `ToastOverlayStack` 与 PIE 运行态顶栏/检视器微染色警示。

### Wave 4：节点图/时间轴/XAML 创作手感升级 + 中英双语词典与全链路 E2E 验收（P1/P2）
- **覆盖台账**：`UX-AUTH-01`、`UX-AUTH-02`、`UX-AUTH-03` 及全套质量门禁
- **关键改动**：
  1. 在 [GraphAndSequencerPane.rs](file:///c:/Projects/AeroStudio/ui/shell/GraphAndSequencerPane.rs) 与 [MotionAndAnimationDeckPane.rs](file:///c:/Projects/AeroStudio/ui/shell/MotionAndAnimationDeckPane.rs) 实现拖线至空白处弹搜索框并自动连线、`Alt+点击` 断线、`Ctrl+D` 复制、`F` 聚焦；重构时间轴为「标尺拨帧 + 轨道框选多关键帧 + `Ctrl+滚轮` 时间缩放 + 关键帧复制粘贴删除 + `,`/`.` 单帧步进」。
  2. 在 [CodeAndXamlPane.rs](file:///c:/Projects/AeroStudio/ui/shell/CodeAndXamlPane.rs) 与 [XamlHierarchyAndStatesPane.rs](file:///c:/Projects/AeroStudio/ui/shell/XamlHierarchyAndStatesPane.rs) 补齐 `Space+左键` 抓手平移与 VSM `[Snap | Play]` 终态直达开关。
  3. **中英双语精准对齐与兼容门禁**：全量新增词条精准编写 `ui/Language-en.xaml` 与 `ui/Language-zh.xaml`（确保中英对称差集为 `0`，并在 `Editor Preferences` 与紧凑语言胶囊中聚焦 `English / 简体中文` 体验；同时以脚本自动向 `Language-{jp,ar}.xaml` 同步英文回退键，确保历史 `T1-CORE-051` / `S3D-04` 自动化套件零破坏全绿通过），完成 `1440×860` 布局零重叠审计与全套 CTest / Unified E2E 回归验证。
