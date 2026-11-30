module Integration.StressHot;

import Aero.Editor;

[EditorPane(id = "stress_pane_v1", title = "Stress Pane V1", zone = "Right", xaml = "ui/StressV1.xaml")]
public class StressPaneV1 {
    public void OnPaneOpen() {
        Log("STRESS_PANE_V1");
    }
}

public class StressHotCommands {
    [MenuItem(path = "Tools/Stress HotV1", priority = 20)]
    public static string RunV1() {
        Log("STRESS_HOT_V1");
        return "stress_v1";
    }
}
