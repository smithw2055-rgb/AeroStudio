module Integration.StressBudget;

import Aero.Editor;

public class StressBudgetCommands {
    [MenuItem(path = "Tools/Stress Budget Trap", priority = 14)]
    public static void InfiniteLoopTrap() {
        int i = 0;
        while (true) {
            i = i + 1;
        }
    }
}
