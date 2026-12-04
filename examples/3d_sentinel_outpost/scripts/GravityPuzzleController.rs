// @aero-asset guid=d3b43000-0001-4000-8000-000000000043
module SentinelOutpost;

import Aero.Engine;
import Aero.Behavior;

public class GravityPuzzleController : Behavior {
    public double ActivationRadius = 1.65;

    private bool _activated = false;
    private long _crateId = 0;

    public void OnStart() {
        this._crateId = FindEntityByUniqueName("GravityCrateBody");
        if (this._crateId > 0) {
            long parentId = GetParent(this._crateId);
            if (parentId > 0) {
                double wx = GetEntityPositionX(parentId) + GetEntityPositionX(this._crateId);
                double wy = GetEntityPositionY(parentId) + GetEntityPositionY(this._crateId);
                double wz = GetEntityPositionZ(parentId) + GetEntityPositionZ(this._crateId);
                SetParent(this._crateId, 0);
                SetEntityPosition(this._crateId, wx, wy, wz);
            }
            AddToGroup(this._crateId, "Props");
        }
    }

    public void OnUpdate(double dt) {
        if (this._activated) {
            return;
        }

        if (this._crateId == 0) {
            this._crateId = FindEntityByUniqueName("GravityCrateBody");
            if (this._crateId > 0) {
                AddToGroup(this._crateId, "Props");
            }
        }

        double px = this.PosX();
        double py = this.PosY();
        double pz = this.PosZ();

        if (this._crateId > 0) {
            double dx = GetEntityPositionX(this._crateId) - px;
            double dz = GetEntityPositionZ(this._crateId) - pz;
            if ((dx * dx + dz * dz) <= (this.ActivationRadius * this.ActivationRadius)) {
                this.ActivateConduitPlate();
                return;
            }
        }

        long hitEnt = OverlapSphere3DFirst(px, py + 0.45, pz, this.ActivationRadius, this.GetEntityId());
        if (hitEnt > 0) {
            long extHit = ResolveExternalEntityId(hitEnt);
            if (IsInGroup(hitEnt, "Props") || IsInGroup(extHit, "Props")) {
                this.ActivateConduitPlate();
            }
        }
    }

    public void OnTriggerEnter(long otherEntity) {
        if (this._activated) { return; }
        long extOther = ResolveExternalEntityId(otherEntity);
        if (IsInGroup(otherEntity, "Props") || IsInGroup(extOther, "Props") || extOther == this._crateId) {
            this.ActivateConduitPlate();
        }
    }

    private void ActivateConduitPlate() {
        if (this._activated) { return; }
        this._activated = true;
        long selfId = this.GetEntityId();
        SetLightColor3D(selfId, 0.12, 1.0, 0.68);
        SetLightIntensity3D(selfId, 3.10);
        PlayAudio3D("audio/GateUnlock.wav", this.PosX(), this.PosY() + 0.4, this.PosZ(), 0.92, 26.0);
        SaveSlot("Sentinel_BridgeActive", "1");
        SetHudText("ObjectiveText", "CONDUIT LOCKED — CROSS ENERGY BRIDGE TO CORE SPIRE");
        this.Emit("BridgeActivated");
        Log("Gravity Conduit pressure plate engaged -> EnergyBridge locked active");
    }
}

public class EnergyBridgeReceiver : Behavior {
    private bool _lockedFullPower = false;

    public void OnBridgeActivated() {
        if (this._lockedFullPower) { return; }
        this._lockedFullPower = true;
        long selfId = this.GetEntityId();
        SetLightColor3D(selfId, 0.10, 1.0, 0.85);
        SetLightIntensity3D(selfId, 3.80);
        SetEntityScale(selfId, 6.4, 0.32, 4.2);
        AddCameraTrauma(0.14);
    }
}
