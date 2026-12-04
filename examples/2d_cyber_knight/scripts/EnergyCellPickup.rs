// @aero-asset guid=c7b32000-0001-4000-8000-000000000034
module CyberKnight;

import Aero.Engine;
import Aero.Behavior;

public class EnergyCellPickup : Behavior {
    public int Value = 100;
    public double BobAmplitude = 0.12;
    public double BobFrequency = 3.2;

    private bool _collected = false;
    private double _baseY = 0.0;
    private double _phase = 0.0;
    private long _playerId = 0;

    private string IntToStr(int v) {
        if (v == 0) { return "0"; }
        bool neg = v < 0;
        int n = neg ? -v : v;
        string digits = "0123456789";
        string s = "";
        while (n > 0) {
            int rem = n % 10;
            s = digits.Substring(rem, 1) + s;
            n = n / 10;
        }
        return neg ? ("-" + s) : s;
    }

    private int ParsePositiveInt(string s) {
        if (s == "") { return 0; }
        int val = 0;
        int i = 0;
        string digits = "0123456789";
        while (i < s.Length) {
            string ch = s.Substring(i, 1);
            int d = digits.IndexOf(ch);
            if (d >= 0) {
                val = val * 10 + d;
            }
            i = i + 1;
        }
        return val;
    }

    public void OnStart() {
        this._baseY = this.PosY();
        this._playerId = FindEntityByUniqueName("Player");
    }

    public void OnUpdate(double dt) {
        if (this._collected) {
            return;
        }
        if (dt > 0.0 && dt <= 0.25) {
            this._phase = this._phase + dt * this.BobFrequency;
            if (this._phase > 6.283185) {
                this._phase = this._phase - 6.283185;
            }
            // Fast polynomial sine approximation for smooth deterministic hover bob
            double u = this._phase < 3.141592 ? this._phase : (this._phase - 3.141592);
            double parabola = (4.0 * u * (3.141592 - u)) / 9.869604;
            double s = this._phase < 3.141592 ? parabola : -parabola;
            this.SetPosition(this.PosX(), this._baseY + s * this.BobAmplitude, this.PosZ());
            SetEntityRotationZ(this.GetEntityId(), s * 8.0);
        }

        if (this._playerId == 0) {
            this._playerId = FindEntityByUniqueName("Player");
        }
        if (this._playerId > 0) {
            long parentId = GetParent(this.GetEntityId());
            double worldX = parentId > 0 ? (GetEntityPositionX(parentId) + this.PosX()) : this.PosX();
            double worldY = parentId > 0 ? (GetEntityPositionY(parentId) + this.PosY()) : this.PosY();
            double dx = GetEntityPositionX(this._playerId) - worldX;
            double dy = GetEntityPositionY(this._playerId) - worldY;
            if (dx > -0.85 && dx < 0.85 && dy > -1.05 && dy < 1.05) {
                this.CollectCell();
            }
        }
    }

    public void OnTriggerEnter(long otherEntity) {
        if (this._collected) {
            return;
        }
        long extOther = ResolveExternalEntityId(otherEntity);
        if (IsInGroup(otherEntity, "Player") || IsInGroup(extOther, "Player") || (this._playerId > 0 && extOther == this._playerId)) {
            this.CollectCell();
        }
    }

    public void OnTriggerEnter2D(long otherEntity) {
        this.OnTriggerEnter(otherEntity);
    }

    private void CollectCell() {
        if (this._collected) {
            return;
        }
        this._collected = true;

        int prevScore = this.ParsePositiveInt(LoadSlot("CyberKnight_Score"));
        int nextScore = prevScore + this.Value;
        SaveSlot("CyberKnight_Score", this.IntToStr(nextScore));
        SetHudText("CellsValueText", this.IntToStr(nextScore));
        PlayAudio("audio/PickupCell.wav", 0.90, false);
        AddCameraTrauma(0.08);

        long selfId = this.GetEntityId();
        long parentId = GetParent(selfId);
        if (parentId > 0) {
            SetEntityActive(parentId, false);
            DestroyEntity(parentId);
        }
        this.DestroySelf();
    }

    public void OnValidate() {
        if (this.Value < 1) { this.Value = 1; }
    }
}
