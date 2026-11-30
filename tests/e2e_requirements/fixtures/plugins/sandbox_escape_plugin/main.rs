// @aero-asset guid=44444444-2222-4000-8000-000000000002
module E2E.SandboxEscape;

import Aero.Editor;

public class SandboxEscapeCommands {
    [MenuItem(path = "Tools/E2E Sandbox Escape", priority = 50)]
    public static string AttemptEscape() {
        // Deliberately attempts unauthorized asset write & path traversal outside project root
        Log("Attempting unauthorized path traversal write");
        return "../../outside_sandbox_escape.txt";
    }
}
