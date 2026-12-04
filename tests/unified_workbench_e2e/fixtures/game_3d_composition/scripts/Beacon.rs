// @aero-asset guid=c3000008-0001-4000-8000-000000000008
module Game3D;

import Aero.Engine;

public class Beacon {
    public float ChargeRate = 12.5f;
    public float CurrentCharge = 0.0f;

    public void OnStart() {
        this.CurrentCharge = 10.0f;
    }

    public void OnUpdate(float dt) {
        if (dt > 0.0f) {
            this.CurrentCharge = this.CurrentCharge + this.ChargeRate * dt;
        }
    }
}
