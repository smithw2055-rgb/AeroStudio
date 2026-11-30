module Integration.StressSibling;

import Aero.Editor;

public class StressSiblingCommands {
    [MenuItem(path = "Tools/Stress Healthy Sibling", priority = 15)]
    public static string HealthyCheck() {
        Log("STRESS_SIBLING_OK");
        return "STRESS_SIBLING_OK";
    }
}
