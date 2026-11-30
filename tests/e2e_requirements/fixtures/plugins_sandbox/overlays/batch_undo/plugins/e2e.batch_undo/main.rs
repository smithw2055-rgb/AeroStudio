module E2E.BatchUndo;

import Aero.Editor;

public class BatchUndoCommands {
    [MenuItem(path = "Tools/Batch Mutate Scene", priority = 10)]
    public static string MutateBatch() {
        Entity.SetPosition(2, 5.0, 0.0, 0.0);
        int a = Scene.CreateEntity("BatchAddedA");
        int b = Scene.CreateEntity("BatchAddedB");
        Entity.SetPosition(a, 1.0, 2.0, 0.0);
        Entity.SetPosition(b, -1.0, 2.0, 0.0);
        Log("BATCH_UNDO_MUTATED");
        return "BATCH_MUTATED";
    }
}
