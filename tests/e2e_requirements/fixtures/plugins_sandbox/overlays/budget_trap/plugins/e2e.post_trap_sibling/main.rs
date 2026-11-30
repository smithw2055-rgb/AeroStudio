module E2E.PostTrapSibling;

import Aero.Editor;

public class PostTrapSiblingCommands {
    [MenuItem(path = "Tools/E2E Post Trap Sibling", priority = 10)]
    public static string RunPostTrap() {
        Log("POST_TRAP_SIBLING_OK");
        return "POST_TRAP_OK";
    }
}
