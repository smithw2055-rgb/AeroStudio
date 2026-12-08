// @aero-asset guid=10bd3248-1e1c-543d-906b-a2b9f5b3d676
module NewActor2D1;

import Aero.Engine;
import Aero.Behavior;

public class NewActor2D1 : Behavior {
    public double MoveSpeed = 5.5;

    public void OnStart() {
        long selfId = this.GetEntityId();
        AnimSetFloat(selfId, "MoveX", 0.0);
        AnimSetFloat(selfId, "MoveY", -1.0);
    }

    public void OnUpdate(double dt) {
        long selfId = this.GetEntityId();
        double mx = GetAxis2DX("Move");
        double my = GetAxis2DY("Move");
        AnimSetFloat(selfId, "MoveX", mx);
        AnimSetFloat(selfId, "MoveY", my);
    }
}
