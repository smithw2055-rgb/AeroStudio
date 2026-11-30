module E2E.CollisionPluginOverride;

import Aero.Editor;

public class CollisionCommands {
    [MenuItem(path = "Tools/Collision Action", priority = 10)]
    public static string RunCollisionAction() {
        Log("Collision project_override_v2 executed");
        return "project_override_v2";
    }
}
