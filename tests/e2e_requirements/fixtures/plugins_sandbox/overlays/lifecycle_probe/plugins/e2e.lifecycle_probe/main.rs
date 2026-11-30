module E2E.LifecycleProbe;

import Aero.Editor;

[AssetImporter(".casset")]
public class ProbeCassetImporter {
    public bool OnImportAsset(string assetPath) {
        Log("LIFE:ImportHook:" + assetPath);
        return true;
    }
}

public class LifecycleProbe {
    public static void OnPluginLoad() {
        Log("LIFE:OnPluginLoad");
    }

    public static void OnPluginUnload() {
        Log("LIFE:OnPluginUnload");
    }

    public static void OnSelectionChanged() {
        Log("LIFE:OnSelectionChanged");
    }

    public static void OnSceneSaved() {
        Log("LIFE:OnSceneSaved");
    }

    public static void BeforePlay() {
        Log("LIFE:BeforePlay");
    }

    public static void AfterPlay() {
        Log("LIFE:AfterPlay");
    }

    public static void AfterHotReload() {
        Log("LIFE:AfterHotReload");
    }

    public static void OnAssetImported(string path) {
        Log("LIFE:OnAssetImported:" + path);
    }
}
