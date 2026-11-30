// @aero-asset guid=88888888-1111-4000-8000-000000000002
module Integration.Fixture;

import Aero.Engine;

public class RichMetaProbe {
    [Range(0.25f, 4.5f)]
    [Step(0.25f)]
    public double FloatRangeProp = 1.5;

    [Color(hdr: true)]
    public string HdrColorProp = "#ffaa33ff";

    [LayerMask]
    public int LayerProp = 1;

    public void OnStart() {
        Log("RichMetaProbe OnStart");
    }
}
