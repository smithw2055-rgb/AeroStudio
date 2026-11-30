module E2E.ReloadMutator;

import Aero.Editor;

public class ReloadMutatorCommands {
    [MenuItem(path = "Tools/Mutate Target V2", priority = 50)]
    public static string MutateToV2() {
        string v2 = Assets.ReadText("plugins/e2e.hotreload_target/v2_source.txt");
        Assets.WriteText("plugins/e2e.hotreload_target/main.rs", v2);
        Log("MUTATOR:WROTE_V2");
        return "MUTATED_V2";
    }

    [MenuItem(path = "Tools/Mutate Target Broken", priority = 51)]
    public static string MutateToBroken() {
        Assets.WriteText("plugins/e2e.hotreload_target/main.rs", "module BrokenSyntax { !!! invalid syntax ;");
        Log("MUTATOR:WROTE_BROKEN");
        return "MUTATED_BROKEN";
    }
}
