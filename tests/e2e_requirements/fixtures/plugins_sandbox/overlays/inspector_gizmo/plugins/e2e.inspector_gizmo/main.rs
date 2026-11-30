module E2E.InspectorGizmo;

import Aero.Editor;

[CustomEditor(target = "E2E.Fixture::SampleBehavior")]
public class SampleBehaviorEditor {
    public string OnInspectorGui() {
        Log("INSPGIZ:OnInspectorGui");
        return "CustomEditorRendered";
    }
}

[PropertyDrawer("E2EFloatDrawer")]
public class E2EFloatDrawerHost {
    public string OnPropertyGui(string fieldName) {
        Log("INSPGIZ:PropertyDrawer:" + fieldName);
        return "DrawerRendered";
    }
}

[SceneGizmo(target = "E2E.Fixture::SampleBehavior")]
public class SampleBehaviorGizmo {
    public void OnSceneGui(int entityId) {
        Log("INSPGIZ:OnSceneGui");
        Gizmos.DrawWireBox(2.0, 0.0, 0.0, 2.5, 2.5, 2.5, 1.0, 0.85, 0.1, 1.0);
        Gizmos.DrawLine(0.0, 0.0, 0.0, 2.0, 2.0, 0.0, 0.1, 1.0, 0.4, 1.0);
    }
}
