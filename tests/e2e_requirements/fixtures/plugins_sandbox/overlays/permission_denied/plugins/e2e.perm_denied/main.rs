module E2E.PermissionDenied;

import Aero.Editor;

[EditorPane(id = "denied_dock_pane", title = "Denied Dock Pane", zone = "Right")]
public class DeniedPane {
    public void OnPaneOpen() {}
}

public class PermissionDeniedCommands {
    [MenuItem(path = "Tools/Perm Deny SceneWrite", priority = 10)]
    public static void TrySceneWrite() {
        Scene.CreateEntity("UnauthorizedEntity");
    }

    [MenuItem(path = "Tools/Perm Deny AssetsWrite", priority = 11)]
    public static void TryAssetsWrite() {
        Assets.WriteText("generated/denied_write.txt", "SHOULD_NOT_EXIST");
    }

    [MenuItem(path = "Tools/Perm Deny PrefsRW", priority = 12)]
    public static void TryPrefsWrite() {
        Prefs.SetString("e2e.denied.pref", "bad");
    }
}
