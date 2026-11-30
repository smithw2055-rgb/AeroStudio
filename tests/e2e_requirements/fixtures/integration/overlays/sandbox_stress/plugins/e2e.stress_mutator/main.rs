module Integration.StressMutator;

import Aero.Editor;

public class StressMutatorCommands {
    [MenuItem(path = "Tools/Stress Mutate V2", priority = 50)]
    public static string MutateToV2() {
        string v2 = Assets.ReadText("plugins/e2e.stress_hot/v2_source.txt");
        Assets.WriteText("plugins/e2e.stress_hot/main.rs", v2);
        Log("STRESS_MUTATOR:WROTE_V2");
        return "STRESS_MUTATED_V2";
    }
}
