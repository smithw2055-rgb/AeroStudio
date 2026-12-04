// @aero-asset guid=c3000007-0001-4000-8000-000000000007
module Game3D;

import Aero.Engine;

public class HudController {
    public string StatusTitle = "MAINWORLD COMMAND HUD";
    public string EnergyDisplay = "Energy: 40 / 100";
    public double EnergyValue = 40.0;
    public bool CombatAlertActive = false;

    public void TriggerBoost() {
        this.EnergyValue = this.EnergyValue >= 100.0 ? 25.0 : (this.EnergyValue + 20.0);
        this.CombatAlertActive = this.EnergyValue >= 80.0;
    }
}
