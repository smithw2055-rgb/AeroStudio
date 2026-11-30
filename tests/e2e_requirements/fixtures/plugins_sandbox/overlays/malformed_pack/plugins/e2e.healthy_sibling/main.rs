module E2E.HealthySibling;

import Aero.Editor;

public class HealthySiblingCommands {
    [MenuItem(path = "Tools/Healthy Sibling Action", priority = 10)]
    public static string RunHealthy() {
        Log("HEALTHY_SIBLING_OK");
        return "SIBLING_OK";
    }
}
