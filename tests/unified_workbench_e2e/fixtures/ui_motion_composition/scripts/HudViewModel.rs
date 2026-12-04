// @aero-asset guid=a1000003-0001-4000-8000-000000000003
module UiMotion;

import Aero.Engine;

public class HudViewModel {
    public string HeaderTitle = "ORB TELEMETRY HUD";
    public double EnergyLevel = 65.0;
    public bool OrbActive = true;

    public void TriggerPulse() {
        this.OrbActive = !this.OrbActive;
        this.EnergyLevel = this.EnergyLevel >= 100.0 ? 25.0 : (this.EnergyLevel + 15.0);
    }
}
