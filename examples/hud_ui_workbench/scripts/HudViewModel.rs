// @aero-asset guid=1b974663-a446-590a-8c67-bfde90f89bb0
module AeroSample;

import Aero.Engine;
import AeroSample.Flow;

public class HudViewModel {
    public double ShieldCapacity = 75.0;
    public string SquadTitle = "Vanguard UI";
    public bool ShowTelemetry = true;
    private UiScreenFlow _flow;

    public void OnStart() {
        this._flow = new UiScreenFlow();
        this._flow.FireTrigger("OpenInventory");
        Log("HudViewModel initialized in state: " + this._flow.GetState());
    }

    public void OnUpdate(double dt) {
        if (this.ShieldCapacity < 100.0) {
            this.ShieldCapacity = this.ShieldCapacity + dt * 2.0;
        }
    }
}
