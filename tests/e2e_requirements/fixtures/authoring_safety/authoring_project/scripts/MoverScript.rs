// @aero-asset guid=44444444-2222-4000-8000-000000000040
module Authoring;

import Aero.Engine;

public class MoverScript {
    public double Speed = 2.5;

    public void OnStart() {
        Log("MoverScript started");
    }

    public void OnSequenceEvent() {
        Log("MoverScript sequence event fired");
    }
}
