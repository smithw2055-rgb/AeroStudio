module Integration.StressPermDeny;

import Aero.Editor;

public class StressPermDenyCommands {
    [MenuItem(path = "Tools/Stress Perm Deny SceneWrite", priority = 10)]
    public static void TrySceneWrite() {
        Scene.CreateEntity("StressUnauthorizedEntity");
    }
}
