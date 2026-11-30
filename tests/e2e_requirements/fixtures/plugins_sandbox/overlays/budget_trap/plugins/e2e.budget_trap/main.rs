module E2E.BudgetTrap;

import Aero.Editor;

public class BudgetTrapCommands {
    [MenuItem(path = "Tools/E2E Budget Trap", priority = 99)]
    public static void InfiniteLoopTrap() {
        int i = 0;
        while (true) {
            i = i + 1;
        }
    }
}
