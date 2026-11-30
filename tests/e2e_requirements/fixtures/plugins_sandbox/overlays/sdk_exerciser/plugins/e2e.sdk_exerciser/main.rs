module E2E.SdkExerciser;

import Aero.Editor;

public class SdkExerciserCommands {
    [MenuItem(path = "Tools/SDK Exercise All", priority = 10)]
    public static string ExerciseAll() {
        int createdId = Scene.CreateEntity("SdkSpawnedEntity");
        Entity.SetPosition(createdId, 3.0, 1.5, -2.0);
        Component.SetProperty(createdId, "Transform", "ScaleX", 2.0);
        Selection.SetSelected(createdId);
        int selId = Selection.GetPrimarySelected();

        Assets.WriteText("generated/sdk_note.txt", "SDK_ASSET_WRITE_OK entity=" + selId);
        string readBack = Assets.ReadText("generated/sdk_note.txt");

        Prefs.SetString("e2e.sdk.key", "prefs_ok_val");
        string prefVal = Prefs.GetString("e2e.sdk.key", "");

        Viewport.SetCameraTarget(3.0, 1.5, -2.0);
        Gizmos.DrawWireBox(3.0, 1.5, -2.0, 1.0, 1.0, 1.0, 0.2, 0.9, 0.5, 1.0);
        string appName = EditorApp.GetProjectName();

        Log("SDK:Selection=" + selId);
        Log("SDK:Assets=" + readBack);
        Log("SDK:Prefs=" + prefVal);
        Log("SDK:EditorApp=" + appName);
        return "SDK_ALL_OK";
    }
}
