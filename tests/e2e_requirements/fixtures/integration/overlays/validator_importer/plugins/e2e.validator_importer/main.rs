module Integration.ValidatorImporter;

import Aero.Editor;

[AssetImporter(".casset")]
public class IntCassetImporter {
    public bool OnImportAsset(string assetPath) {
        string raw = Assets.ReadText(assetPath);
        if (raw == "" || !raw.Contains("CASSET_V1")) {
            Log("INT_IMP:REJECT:" + assetPath);
            return false;
        }
        Assets.WriteText(assetPath + ".import", "{\"importer\":\"e2e.validator_importer\",\"format\":\"CASSET_V1\"}");
        Log("INT_IMP:OK:" + assetPath);
        return true;
    }
}

public class IntValidatorLifecycle {
    public static void OnSceneSaved() {
        Log("INT_IMP:OnSceneSaved");
    }

    public static void OnAssetImported(string path) {
        Log("INT_IMP:OnAssetImported:" + path);
    }
}
