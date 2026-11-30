module E2E.DisabledPlugin;

import Aero.Editor;

[EditorPane(id = "disabled_pane_id", title = "Should Never Appear", zone = "Right")]
public class DisabledPane {
    public void OnPaneOpen() {
        Log("DISABLED_PANE_OPENED");
    }
}

public class DisabledCommands {
    [MenuItem(path = "Tools/Disabled Action", priority = 10)]
    public static string RunDisabled() {
        Log("DISABLED_ACTION_RAN");
        return "SHOULD_NOT_RUN";
    }
}
