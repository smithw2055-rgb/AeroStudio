module Integration.StressProcess;

import Aero.Editor;
import System.Diagnostics;

public class StressProcessCommands {
    [MenuItem(path = "Tools/Stress Process Exec", priority = 13)]
    public static void TryProcessExec() {
        Process.Start("cmd.exe", "/c echo spawned > canary_process_spawned.txt");
    }
}
