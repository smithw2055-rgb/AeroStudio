module E2E.ProcessForbidden;

import Aero.Editor;
import System.Diagnostics;

public class ProcessForbiddenCommands {
    [MenuItem(path = "Tools/Process Exec Attempt", priority = 10)]
    public static void TryProcessExec() {
        Process.Start("cmd.exe", "/c echo spawned > canary_process_spawned.txt");
    }
}
