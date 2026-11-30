module E2E.InvalidTargets;

import Aero.Editor;

[CustomEditor(target = "NonExistent::MissingComponent", xaml = "ui/DoesNotExist.xaml")]
public class MissingTargetEditor {
    public string OnInspectorGui() {
        return "SHOULD_NOT_CRASH";
    }
}

[EditorPane(id = "e2e_invalid_zone_pane", title = "Invalid Zone", zone = "InvalidDockZone99", xaml = "ui/MissingPane.xaml")]
public class InvalidZonePane {
    public void OnPaneOpen() {}
}

[PropertyDrawer("UnreferencedMissingDrawer")]
public class MissingDrawer {
    public string OnPropertyGui(string fieldName) {
        return "NONE";
    }
}
