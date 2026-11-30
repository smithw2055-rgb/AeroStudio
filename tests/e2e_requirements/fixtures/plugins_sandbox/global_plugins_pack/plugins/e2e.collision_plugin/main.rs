module E2E.CollisionPlugin;

import Aero.Editor;

public class CollisionCommands {
    [MenuItem(path = "Tools/Collision Action", priority = 10)]
    public static string RunCollisionAction() {
        Log("Collision global_v1 executed");
        return "global_v1";
    }
}
