// @aero-asset guid=d3b43000-0001-4000-8000-000000000045
module SentinelOutpost;

import Aero.Engine;
import Aero.Behavior;

public class HoloTerminalController : Behavior {
    public double InteractRadius = 3.6;

    private bool _unlocked = false;
    private bool _wasInteractPressed = false;
    private long _playerId = 0;
    private long _gateRootId = 0;
    private long _gateBarrierId = 0;

    public void OnStart() {
        this._playerId = FindEntityByUniqueName("Player");
        this._gateRootId = FindEntityByUniqueName("ForceGateRoot");
        this._gateBarrierId = FindEntityByUniqueName("ForceGateBarrier");
    }

    public void OnUpdate(double dt) {
        if (this._unlocked) {
            return;
        }
        if (this._playerId == 0) {
            this._playerId = FindEntityByUniqueName("Player");
        }
        if (this._gateBarrierId == 0) {
            this._gateBarrierId = FindEntityByUniqueName("ForceGateBarrier");
        }
        if (this._gateRootId == 0) {
            this._gateRootId = FindEntityByUniqueName("ForceGateRoot");
        }

        bool interactDown = IsActionPressed("Interact");
        bool interactEdge = IsActionJustPressed("Interact") || (interactDown && !this._wasInteractPressed);
        this._wasInteractPressed = interactDown;

        if (this._playerId > 0 && interactEdge) {
            double dx = GetEntityPositionX(this._playerId) - this.PosX();
            double dz = GetEntityPositionZ(this._playerId) - this.PosZ();
            if ((dx * dx + dz * dz) <= (this.InteractRadius * this.InteractRadius)) {
                this.UnlockSecurityGate();
            }
        }
    }

    public void OnTerminalOverrideClicked() {
        this.UnlockSecurityGate();
    }

    public void UnlockSecurityGate() {
        if (this._unlocked) { return; }
        this._unlocked = true;

        long selfId = this.GetEntityId();
        SetLightColor3D(selfId, 0.12, 1.0, 0.72);
        SetLightIntensity3D(selfId, 2.40);

        if (this._gateRootId > 0) {
            SetLightColor3D(this._gateRootId, 0.12, 1.0, 0.72);
            SetLightIntensity3D(this._gateRootId, 2.50);
        }
        if (this._gateBarrierId > 0) {
            SetEntityActive(this._gateBarrierId, false);
        }

        PlayAudio3D("audio/GateUnlock.wav", this.PosX(), this.PosY(), this.PosZ(), 0.92, 26.0);
        SaveSlot("Sentinel_GateUnlocked", "1");
        this.Emit("GateUnlocked");
        Log("HoloTerminal security override accepted -> ForceGate_ZoneA unlocked");
    }
}
