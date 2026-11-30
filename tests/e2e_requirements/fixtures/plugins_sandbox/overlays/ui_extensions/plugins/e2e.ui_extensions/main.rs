module E2E.UiExtensions;

import Aero.Editor;

[EditorPane(id = "e2e_custom_pane", title = "E2E Custom Pane", zone = "Right", xaml = "ui/CustomPane.xaml")]
public class CustomPaneHost {
    public void OnPaneOpen() {
        Log("UIEXT:OnPaneOpen");
    }
}

public class UiExtensionActions {
    [MenuItem(path = "Tools/UI Ext Menu", shortcut = "Ctrl+Alt+U", priority = 10)]
    public static string RunMenu() {
        Log("UIEXT:MenuItem");
        return "MENU_OK";
    }

    [ToolbarButton(id = "E2E Toolbar Action", label = "E2E Tool", tooltip = "Run E2E toolbar action")]
    public static string RunToolbar() {
        Log("UIEXT:ToolbarButton");
        return "TOOLBAR_OK";
    }

    [ContextMenu(id = "E2E Context Action", target = "Outliner", label = "E2E Context")]
    public static string RunContext() {
        Log("UIEXT:ContextMenu");
        return "CONTEXT_OK";
    }
}
