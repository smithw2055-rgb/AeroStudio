// @aero-asset guid=d3b43000-0001-4000-8000-000000000042
module SentinelOutpost;

import Aero.Engine;
import Aero.Behavior;
import SentinelOutpost.AI;

public class SentinelController : Behavior {
    public double PatrolRange = 4.5;
    public double MoveSpeed = 3.2;
    public double AggroRadius = 8.5;
    public int MaxHp = 3;
    public int CurrentHp = 3;

    private SentinelAI _fsm;
    private long _anchorParentId = 0;
    private long _playerId = 0;
    private double _homeX = 0.0;
    private double _homeZ = -18.5;
    private double _patrolDir = 1.0;
    private double _stunTimer = 0.0;
    private double _attackCooldown = 0.0;
    private double _retargetTimer = 0.0;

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
        long selfId = this.GetEntityId();
        long parentId = GetParent(selfId);
        if (parentId > 0) {
            this._anchorParentId = parentId;
            double wx = GetEntityPositionX(parentId) + this.PosX();
            double wy = GetEntityPositionY(parentId) + this.PosY();
            double wz = GetEntityPositionZ(parentId) + this.PosZ();
            SetParent(selfId, 0);
            this.SetPosition(wx, wy, wz);
        }

        AddToGroup(selfId, "Enemy");
        this._homeX = this.PosX();
        this._homeZ = this.PosZ();
        this.CurrentHp = this.MaxHp;
        this._playerId = FindEntityByUniqueName("Player");

        this._fsm = new SentinelAI();
        this._fsm.DispatchStateOnEnter("Patrol");
        this.OnEnterPatrol();
    }

    public void OnEnterPatrol() {
        long selfId = this.GetEntityId();
        this.CrossFadeAnim3D("Patrol", 0.20, true);
        SetLightColor3D(selfId, 1.0, 0.58, 0.14);
        SetLightIntensity3D(selfId, 1.35);
        double wpX = this._homeX + this._patrolDir * this.PatrolRange;
        this.SetNavTarget3D(wpX, 0.0, this._homeZ);
    }

    public void OnTickPatrol(double dt) {
        double wpX = this._homeX + this._patrolDir * this.PatrolRange;
        double dx = wpX - this.PosX();
        double absDx = dx < 0.0 ? -dx : dx;
        if (absDx < 0.85 || this.IsOnWall3D()) {
            this._patrolDir = -this._patrolDir;
            wpX = this._homeX + this._patrolDir * this.PatrolRange;
            this.SetNavTarget3D(wpX, 0.0, this._homeZ);
        }
        this.LookAt3D(wpX, this.PosY(), this._homeZ);
    }

    public void OnEnterChase() {
        long selfId = this.GetEntityId();
        this.CrossFadeAnim3D("Chase", 0.15, true);
        SetLightColor3D(selfId, 1.0, 0.16, 0.22);
        SetLightIntensity3D(selfId, 2.25);
        PlayAudio3D("audio/SentinelAlert.wav", this.PosX(), this.PosY() + 0.6, this.PosZ(), 0.88, 26.0);
        SetHudText("ThreatStatusText", "SENTINELS: ENGAGING");
        this._retargetTimer = 0.0;
    }

    public void OnTickChase(double dt) {
        if (this._playerId <= 0) { return; }
        double px = GetEntityPositionX(this._playerId);
        double pz = GetEntityPositionZ(this._playerId);
        this.LookAt3D(px, this.PosY(), pz);

        this._retargetTimer = this._retargetTimer - dt;
        if (this._retargetTimer <= 0.0) {
            this._retargetTimer = 0.25;
            this.SetNavTarget3D(px, 0.0, pz);
        }

        double dx = px - this.PosX();
        double dz = pz - this.PosZ();
        double distSq = dx * dx + dz * dz;
        if (distSq < 2.56 && this._attackCooldown <= 0.0) {
            this._attackCooldown = 1.15;
            SaveSlot("Sentinel_PlayerHit", "15");
            PlayAudio3D("audio/PulseShot.wav", this.PosX(), this.PosY() + 0.5, this.PosZ(), 0.80, 22.0);
        }
    }

    public void OnEnterStunned() {
        long selfId = this.GetEntityId();
        this._stunTimer = 0.65;
        this.CrossFadeAnim3D("Stunned", 0.10, false);
        SetLightColor3D(selfId, 0.18, 0.92, 1.0);
        SetLightIntensity3D(selfId, 2.60);
        this.SetNavTarget3D(this.PosX(), 0.0, this.PosZ());
    }

    public void OnTickStunned(double dt) {
        this._stunTimer = this._stunTimer - dt;
        if (this._stunTimer <= 0.0) {
            if (this._fsm.FireTrigger("RecoverAlert")) {
                this.OnEnterChase();
            } else if (this._fsm.FireTrigger("Recover")) {
                this.OnEnterPatrol();
            }
        }
    }

    public void OnUpdate(double dt) {
        if (dt <= 0.0 || dt > 0.25) {
            dt = 1.0 / 60.0;
        }
        if (this._attackCooldown > 0.0) {
            this._attackCooldown = this._attackCooldown - dt;
        }

        long selfId = this.GetEntityId();
        string hitSlot = LoadSlot("Sentinel_HitTarget");
        if (hitSlot != "" && this.ParsePositiveInt(hitSlot) == (int)selfId) {
            SaveSlot("Sentinel_HitTarget", "");
            this.ApplyDamage(1);
            if (this.CurrentHp <= 0) {
                return;
            }
        }

        if (this._playerId == 0) {
            this._playerId = FindEntityByUniqueName("Player");
        }

        this._fsm.Update(dt);
        string st = this._fsm.GetState();
        if (this._playerId > 0 && st != "Stunned") {
            double dx = GetEntityPositionX(this._playerId) - this.PosX();
            double dz = GetEntityPositionZ(this._playerId) - this.PosZ();
            double distSq = dx * dx + dz * dz;
            double aggroSq = this.AggroRadius * this.AggroRadius;
            double leashSq = (this.AggroRadius + 4.5) * (this.AggroRadius + 4.5);

            if (st == "Patrol" && distSq <= aggroSq) {
                if (this._fsm.FireTrigger("SpotPlayer")) {
                    this.OnEnterChase();
                    st = "Chase";
                }
            } else if (st == "Chase" && distSq > leashSq) {
                if (this._fsm.FireTrigger("LostPlayer")) {
                    SetHudText("ThreatStatusText", "SENTINELS: PATROL");
                    this.OnEnterPatrol();
                    st = "Patrol";
                }
            }
        }

        if (st == "Patrol") {
            this.OnTickPatrol(dt);
        } else if (st == "Chase") {
            this.OnTickChase(dt);
        } else {
            this.OnTickStunned(dt);
        }
    }

    public void ApplyDamage(int amount) {
        if (this.CurrentHp <= 0) { return; }
        this.CurrentHp = this.CurrentHp - amount;
        PlayAudio3D("audio/CrateImpact.wav", this.PosX(), this.PosY() + 0.5, this.PosZ(), 0.90, 24.0);

        if (this.CurrentHp <= 0) {
            int kills = this.ParsePositiveInt(LoadSlot("Sentinel_Kills")) + 1;
            SaveSlot("Sentinel_Kills", this.IntToStr(kills));
            SetHudText("ThreatStatusText", "SENTINELS NEUTRALIZED: " + this.IntToStr(kills));
            AddCameraTrauma(0.28);
            if (this._anchorParentId > 0) {
                DestroyEntity(this._anchorParentId);
            }
            this.DestroySelf();
            return;
        }

        if (this._fsm != null && this._fsm.FireTrigger("TakeHit")) {
            this.OnEnterStunned();
        }
    }
}
