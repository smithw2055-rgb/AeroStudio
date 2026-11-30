// @aero-asset guid=55555555-1111-4000-8000-000000000003
module E2E.Fixture;

import Aero.Engine;

public class DrawerTarget {
    [PropertyDrawer("E2EFloatDrawer")]
    public double CustomMeter = 0.75;

    public void OnStart() {
        Log("DrawerTarget OnStart");
    }
}
