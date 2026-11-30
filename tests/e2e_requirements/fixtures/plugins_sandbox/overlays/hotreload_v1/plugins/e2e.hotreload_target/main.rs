module E2E.HotReloadTarget;

import Aero.Editor;

[CustomEditor(target = "E2E.Fixture::HotTargetV1")]
public class HotTargetV1Editor {
    public string OnInspectorGui() {
        return "HotEditorV1";
    }
}

[EditorPane(id = "hot_pane_v1", title = "Hot Pane V1", zone = "Right", xaml = "ui/HotPaneV1.xaml")]
public class HotPaneV1 {
    public void OnPaneOpen() {
        Log("HOT_PANE_V1");
    }
}

public class HotReloadCommands {
    [MenuItem(path = "Tools/HotV1", priority = 10)]
    public static string RunV1() {
        Log("HOT_V1_RUN");
        return "v1";
    }
}
