// @aero-asset guid=c7b32000-0001-4000-8000-000000000033
module CyberKnight;

import Aero.Engine;
import Aero.Behavior;
import CyberKnight.AI;

public class DroneController : Behavior {
    public double PatrolRange = 3.0;
    public double MoveSpeed = 2.4;
    public int MaxHp = 2;
    public int CurrentHp = 2;

    private DroneAI _fsm;
    private long _anchorParentId = 0;
    private long _playerId = 0;
    private double _homeX = 0.0;
    private double _homeY = 0.0;
    private double _dir = -1.0;
    private double _stunTimer = 0.0;
    private double _hitFlashTimer = 0.0;
    private double _hurtCooldown = 0.0;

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
        this._homeY = this.PosY();
        this.CurrentHp = this.MaxHp;
        this._playerId = FindEntityByUniqueName("Player");

        this._fsm = new DroneAI();
        this.OnEnterPatrol();
    }

    public void OnEnterPatrol() {
        this.SetSpriteColor(1.0, 1.0, 1.0, 1.0);
    }

    public void OnTickPatrol(double dt) {
        double dxHome = this.PosX() - this._homeX;
        if (dxHome > this.PatrolRange) {
            this._dir = -1.0;
        } else if (dxHome < -this.PatrolRange) {
            this._dir = 1.0;
        }
        if (this.IsOnWall2D()) {
            this._dir = -this._dir;
        }
        this.SetFlip2D(this._dir < 0.0, false);
        this.MoveAndSlide2D(this._dir * this.MoveSpeed, -6.0, dt);
    }

    public void OnEnterChase() {
        this.SetSpriteColor(1.0, 0.72, 0.72, 1.0);
    }

    public void OnTickChase(double dt) {
        if (this._playerId > 0) {
            double px = GetEntityPositionX(this._playerId);
            this._dir = px >= this.PosX() ? 1.0 : -1.0;
        }
        this.SetFlip2D(this._dir < 0.0, false);
        this.MoveAndSlide2D(this._dir * (this.MoveSpeed * 1.35), -6.0, dt);
    }

    public void OnEnterStunned() {
        this._stunTimer = 0.45;
        this.SetSpriteColor(1.0, 0.30, 0.45, 1.0);
    }

    public void OnTickStunned(double dt) {
        this._stunTimer = this._stunTimer - dt;
        this.MoveAndSlide2D(0.0, -6.0, dt);
        if (this._stunTimer <= 0.0) {
            if (this._fsm.FireTrigger("Recover")) {
                this.OnEnterPatrol();
            }
        }
    }

    public void OnUpdate(double dt) {
        if (dt <= 0.0 || dt > 0.25) {
            dt = 1.0 / 60.0;
        }
        if (this._hurtCooldown > 0.0) {
            this._hurtCooldown = this._hurtCooldown - dt;
        }
        if (this._hitFlashTimer > 0.0) {
            this._hitFlashTimer = this._hitFlashTimer - dt;
            if (this._hitFlashTimer <= 0.0 && this._fsm.GetState() != "Stunned") {
                this.SetSpriteColor(1.0, 1.0, 1.0, 1.0);
            }
        }

        // Check if KnightController registered a direct OverlapBox2DFirst hit on this drone
        string hitSlot = LoadSlot("CyberKnight_HitTarget");
        if (hitSlot != "" && this.ParsePositiveInt(hitSlot) == (int)this.GetEntityId()) {
            SaveSlot("CyberKnight_HitTarget", "");
            this.ApplyDamage(1);
            if (this.CurrentHp <= 0) {
                return;
            }
        }

        if (this._playerId == 0) {
            this._playerId = FindEntityByUniqueName("Player");
        }

        string st = this._fsm.GetState();
        if (this._playerId > 0 && st != "Stunned") {
            double dist = GetEntityPositionX(this._playerId) - this.PosX();
            double absDist = dist < 0.0 ? -dist : dist;
            if (st == "Patrol" && absDist < 4.2) {
                if (this._fsm.FireTrigger("SpotPlayer")) {
                    this.OnEnterChase();
                    st = "Chase";
                }
            } else if (st == "Chase" && absDist > 6.0) {
                if (this._fsm.FireTrigger("LostPlayer")) {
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

    public void OnHurtboxHit(long attackerEntity) {
        this.ApplyDamage(1);
    }

    public void ApplyDamage(int amount) {
        if (this._hurtCooldown > 0.0 || this.CurrentHp <= 0) {
            return;
        }
        this._hurtCooldown = 0.18;
        this._hitFlashTimer = 0.20;
        this.CurrentHp = this.CurrentHp - amount;
        if (this._fsm != null && this._fsm.FireTrigger("TakeHit")) {
            this.OnEnterStunned();
        }

        if (this.CurrentHp <= 0) {
            int curScore = this.ParsePositiveInt(LoadSlot("CyberKnight_Score"));
            int nextScore = curScore + 150;
            SaveSlot("CyberKnight_Score", this.IntToStr(nextScore));
            SetHudText("CellsValueText", this.IntToStr(nextScore));
            AddCameraTrauma(0.38);
            if (this._anchorParentId > 0) {
                DestroyEntity(this._anchorParentId);
            }
            this.DestroySelf();
        }
    }

    public void OnValidate() {
        if (this.PatrolRange < 0.2) { this.PatrolRange = 0.2; }
        if (this.MoveSpeed < 0.1) { this.MoveSpeed = 0.1; }
        if (this.MaxHp < 1) { this.MaxHp = 1; }
    }
}
