// @aero-asset guid=d3b43000-0001-4000-8000-000000000044
module SentinelOutpost;

import Aero.Engine;
import Aero.Behavior;

public class StarfallCorePickup : Behavior {
    public double SpinSpeed = 65.0;
    public double PickupRadius = 2.10;

    private bool _secured = false;
    private double _baseY = 1.45;
    private double _phase = 0.0;
    private double _yawDeg = 0.0;
    private long _playerId = 0;

    public void OnStart() {
        this._baseY = this.PosY();
        this._playerId = FindEntityByUniqueName("Player");
    }

    public void OnUpdate(double dt) {
        if (this._secured) {
            return;
        }
        if (dt > 0.0 && dt <= 0.25) {
            this._yawDeg = this._yawDeg + this.SpinSpeed * dt;
            if (this._yawDeg >= 360.0) {
                this._yawDeg = this._yawDeg - 360.0;
            }
            this._phase = this._phase + dt * 2.8;
            if (this._phase > 6.283185) {
                this._phase = this._phase - 6.283185;
            }
            double u = this._phase < 3.141592 ? this._phase : (this._phase - 3.141592);
            double parabola = (4.0 * u * (3.141592 - u)) / 9.869604;
            double s = this._phase < 3.141592 ? parabola : -parabola;

            long selfId = this.GetEntityId();
            this.SetPosition(this.PosX(), this._baseY + s * 0.18, this.PosZ());
            SetEntityRotation(selfId, 0.0, this._yawDeg, 0.0);
            SetLightIntensity3D(selfId, 2.85 + s * 0.55);
        }

        if (this._playerId == 0) {
            this._playerId = FindEntityByUniqueName("Player");
        }
        if (this._playerId > 0) {
            double dx = GetEntityPositionX(this._playerId) - this.PosX();
            double dy = GetEntityPositionY(this._playerId) - this.PosY();
            double dz = GetEntityPositionZ(this._playerId) - this.PosZ();
            double distSq = dx * dx + dy * dy + dz * dz;
            if (distSq <= (this.PickupRadius * this.PickupRadius)) {
                this.SecureCore();
            }
        }
    }

    public void OnTriggerEnter(long otherEntity) {
        if (this._secured) { return; }
        long extOther = ResolveExternalEntityId(otherEntity);
        if (IsInGroup(otherEntity, "Player") || IsInGroup(extOther, "Player") || extOther == this._playerId) {
            this.SecureCore();
        }
    }

    private void SecureCore() {
        if (this._secured) { return; }
        this._secured = true;

        PlayAudio3D("audio/OutpostVictory.wav", this.PosX(), this.PosY(), this.PosZ(), 1.0, 36.0);
        AddCameraTrauma(0.28);
        this.SetParticleEmitting3D(false);
        SaveSlot("Sentinel_CoreSecured", "1");

        SetHudText("ObjectiveText", "MISSION COMPLETE — STARFALL CORE SECURED");
        SetHudText("ThreatStatusText", "SECTOR CLEAR");
        SetHudText("StatusBannerText", "STARFALL CORE SECURED — OUTPOST LIBERATED!");
        SetHudVisible("VictoryBanner", true);
        SetHudState("Victory");

        SetEntityActive(this.GetEntityId(), false);
        Log("Starfall Core secured! Sentinel Outpost liberated.");
    }
}
