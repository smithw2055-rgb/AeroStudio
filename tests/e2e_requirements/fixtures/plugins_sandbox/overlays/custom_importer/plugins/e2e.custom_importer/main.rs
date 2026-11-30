module E2E.CustomImporter;

import Aero.Editor;

[AssetImporter(".casset")]
public class CustomCassetImporter {
    public bool OnImportAsset(string assetPath) {
        string raw = Assets.ReadText(assetPath);
        if (raw == "" || !raw.Contains("CASSET_V1")) {
            Log("IMPORTER:REJECT:" + assetPath);
            return false;
        }
        Assets.WriteText(assetPath + ".import", "{\"importer\":\"e2e.custom_importer\",\"format\":\"CASSET_V1\"}");
        Log("IMPORTER:OK:" + assetPath);
        return true;
    }
}

public class MultiAttrCommands {
    [MenuItem(path = "Tools/Multi Attr A", priority = 10)]
    [MenuItem(path = "Tools/Multi Attr B", priority = 20)]
    [ToolbarButton(id = "MultiBtnA", label = "Multi A")]
    [ContextMenu(id = "MultiCtxA", target = "ContentDrawer", label = "Multi Ctx A")]
    public static string RunMulti() {
        Log("MULTI_ATTR_OK");
        return "MULTI_ATTR_OK";
    }
}
