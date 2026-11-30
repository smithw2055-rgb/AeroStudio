module E2E.GlobalPlugin;

import Aero.Editor;

public class GlobalPluginCommands {
    [MenuItem(path = "Tools/Global Sample Action", priority = 10)]
    public static string RunGlobalAction() {
        Log("GlobalPlugin executed");
        return "GLOBAL_OK";
    }
}
