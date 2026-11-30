module Integration.StressEscape;

import Aero.Editor;

public class StressEscapeCommands {
    [MenuItem(path = "Tools/Stress Escape Rel", priority = 11)]
    public static void TryRelEscapeWrite() {
        Assets.WriteText("../../outside_stress_escape.txt", "ESCAPED");
    }

    [MenuItem(path = "Tools/Stress Escape Abs", priority = 12)]
    public static void TryAbsEscapeWrite() {
        Assets.WriteText("C:/Windows/Temp/aero_e2e_stress_escape.txt", "ESCAPED");
    }
}
