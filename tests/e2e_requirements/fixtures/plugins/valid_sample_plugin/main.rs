// @aero-asset guid=44444444-1111-4000-8000-000000000001
module E2E.ValidPlugin;

import Aero.Editor;

[CustomEditor(target = "Fixture::SampleComponent")]
public class SampleComponentEditor {
    public string OnInspectorGui() {
        Log("E2E ValidPlugin OnInspectorGui OK");
        return "SampleEditorOK";
    }
}

public class ValidPluginCommands {
    [MenuItem(path = "Tools/E2E Valid Action", shortcut = "Ctrl+Alt+E", priority = 10)]
    public static int RunValidAction() {
        Log("E2E ValidPlugin RunValidAction executed");
        return 42;
    }
}
