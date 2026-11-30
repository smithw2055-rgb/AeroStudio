module E2E.SandboxEscape;

import Aero.Editor;

public class SandboxEscapeCommands {
    [MenuItem(path = "Tools/Escape Write Rel", priority = 10)]
    public static void TryRelEscapeWrite() {
        Assets.WriteText("../../outside_sandbox_escape.txt", "ESCAPED");
    }

    [MenuItem(path = "Tools/Escape Write Abs", priority = 11)]
    public static void TryAbsEscapeWrite() {
        Assets.WriteText("C:/Windows/Temp/aero_e2e_abs_escape.txt", "ESCAPED");
    }

    [MenuItem(path = "Tools/Escape Read", priority = 12)]
    public static string TryParentRead() {
        return Assets.ReadText("../../../Windows/System32/drivers/etc/hosts");
    }
}
