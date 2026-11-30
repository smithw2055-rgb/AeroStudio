module Integration.GizmoBatch;

import Aero.Editor;

[SceneGizmo(target = "E2E.Fixture::SampleBehavior")]
public class SampleBehaviorIntGizmo {
    public void OnSceneGui(int entityId) {
        Log("INT_GIZMO:OnSceneGui");
        Gizmos.DrawWireBox(2.0, 0.0, 0.0, 2.5, 2.5, 2.5, 1.0, 0.85, 0.1, 1.0);
        Gizmos.DrawLine(0.0, 0.0, 0.0, 2.0, 2.0, 0.0, 0.1, 1.0, 0.4, 1.0);
    }
}

public class IntBatchCommands {
    [MenuItem(path = "Tools/Int Batch Mutate", priority = 10)]
    public static string MutateBatch() {
        Entity.SetPosition(2, 4.0, 0.0, 0.0);
        int a = Scene.CreateEntity("IntAddedA");
        int b = Scene.CreateEntity("IntAddedB");
        Entity.SetPosition(a, 1.0, 2.0, 0.0);
        Entity.SetPosition(b, -1.0, 2.0, 0.0);
        Log("INT_BATCH_MUTATED");
        return "INT_BATCH_OK";
    }
}
