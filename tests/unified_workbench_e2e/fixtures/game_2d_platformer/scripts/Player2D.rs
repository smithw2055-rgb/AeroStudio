// @aero-asset guid=b2000003-0001-4000-8000-000000000003
module Platformer2D;

import Aero.Engine;

public class Player2D {
    public float MoveSpeed = 5.0f;
    public int Coins = 0;
    public bool Grounded = true;

    public void OnStart() {
        Log("Player2D ready");
    }

    public void OnUpdate(float dt) {
        if (dt > 0.0f && this.Grounded) {
            this.MoveSpeed = 5.0f;
        }
    }
}
