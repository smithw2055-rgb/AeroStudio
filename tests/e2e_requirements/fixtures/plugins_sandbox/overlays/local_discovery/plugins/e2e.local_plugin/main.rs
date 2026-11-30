module E2E.LocalPlugin;

import Aero.Editor;

public class LocalPluginCommands {
    [MenuItem(path = "Tools/Local Sample Action", priority = 20)]
    public static string RunLocalAction() {
        Log("LocalPlugin executed");
        return "LOCAL_OK";
    }
}
