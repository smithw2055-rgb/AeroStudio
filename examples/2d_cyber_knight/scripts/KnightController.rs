// @aero-asset guid=c7b32000-0001-4000-8000-000000000032
module CyberKnight;

import Aero.Engine;
import Aero.Behavior;

public class KnightController : Behavior {
    public double MoveSpeed = 6.2;
    public double JumpVelocity = 12.4;
    public double Gravity = 28.0;
    public int MaxHp = 100;
    public int CurrentHp = 100;
    public int ComboCount = 0;

    private double _velY = 0.0;
    private double _facing = 1.0;
    private double _coyoteTimer = 0.0;
    private double _attackCooldown = 0.0;
    private double _slashFxTimer = 0.0;
    private double _comboDecayTimer = 0.0;
    private double _invulnTimer = 0.0;
    private double _spawnX = -2.6;
    private double _spawnY = -1.15;
    private bool _paused = false;
    private bool _victory = false;
    private bool _wasJumpPressed = false;
    private bool _wasAttackPressed = false;

    private long _camId = 0;
    private long _bladeRigId = 0;
    private long _slashFxId = 0;
    private long _hazardId = 0;
    private long _portalId = 0;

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

    public void OnStart() {
        long selfId = this.GetEntityId();
        AddToGroup(selfId, "Player");

        this._spawnX = this.PosX();
        this._spawnY = this.PosY();
        this.CurrentHp = this.MaxHp;

        this._camId = FindEntityByUniqueName("MainCam2D");
        this._bladeRigId = FindEntityByUniqueName("KnightBladeRig");
        this._slashFxId = FindEntityByUniqueName("KnightSlashArcFX");
        this._hazardId = FindEntityByUniqueName("HazardSpikes");
        this._portalId = FindEntityByUniqueName("PortalGoalTrigger");
        if (this._portalId == 0) {
            this._portalId = FindEntityByUniqueName("ExitPortal");
        }

        SaveSlot("CyberKnight_Score", "0");
        SaveSlot("CyberKnight_SlashSeq", "0");

        SetHudText("HpValueText", this.IntToStr(this.CurrentHp) + " / " + this.IntToStr(this.MaxHp));
        SetHudText("CellsValueText", "0");
        SetHudText("ComboText", "x0");
        SetHudVisible("ComboBadge", false);
        SetHudVisible("VictoryBanner", false);
        SetHudText("StatusBannerText", "NEON RUINS — REACH THE PORTAL");
        SetHudState("Normal");
        Log("CyberKnightHero online at Neon Ruins");
    }

    public void OnUpdate(double dt) {
        if (dt <= 0.0 || dt > 0.25) {
            dt = 1.0 / 60.0;
        }

        if (IsActionJustPressed("Pause")) {
            this._paused = !this._paused;
            if (this._paused) {
                SetHudText("StatusBannerText", "SYSTEM PAUSED — PRESS [P] TO RESUME");
                SetHudState("Paused");
            } else {
                SetHudText("StatusBannerText", "NEON RUINS — ONLINE");
                this.RefreshHealthHudState();
            }
        }

        if (this._paused || this._victory) {
            return;
        }

        if (this._attackCooldown > 0.0) {
            this._attackCooldown = this._attackCooldown - dt;
        }
        if (this._invulnTimer > 0.0) {
            this._invulnTimer = this._invulnTimer - dt;
        }
        if (this._slashFxTimer > 0.0) {
            this._slashFxTimer = this._slashFxTimer - dt;
            if (this._slashFxTimer <= 0.0 && this._slashFxId > 0) {
                SetSpriteColor2D(this._slashFxId, 1.0, 1.0, 1.0, 0.0);
            }
        }
        if (this._comboDecayTimer > 0.0) {
            this._comboDecayTimer = this._comboDecayTimer - dt;
            if (this._comboDecayTimer <= 0.0 && this.ComboCount > 0) {
                this.ComboCount = 0;
                SetHudText("ComboText", "x0");
                SetHudVisible("ComboBadge", false);
            }
        }

        // Horizontal movement (supports both Move axis and direct MoveLeft/MoveRight action injection)
        double moveX = GetAxis2DX("Move");
        if (moveX > -0.01 && moveX < 0.01) {
            if (IsActionPressed("MoveRight")) { moveX = moveX + 1.0; }
            if (IsActionPressed("MoveLeft")) { moveX = moveX - 1.0; }
        }

        if (moveX < -0.05) {
            this._facing = -1.0;
            this.SetFlip2D(true, false);
            if (this._bladeRigId > 0) {
                SetEntityPosition(this._bladeRigId, -0.25, 0.05, 0.0);
                SetEntityScale(this._bladeRigId, -1.0, 1.0, 1.0);
            }
            if (this._slashFxId > 0) {
                SetEntityPosition(this._slashFxId, -0.85, 0.05, 0.0);
                SetSpriteFlip2D(this._slashFxId, true, false);
            }
        } else if (moveX > 0.05) {
            this._facing = 1.0;
            this.SetFlip2D(false, false);
            if (this._bladeRigId > 0) {
                SetEntityPosition(this._bladeRigId, 0.25, 0.05, 0.0);
                SetEntityScale(this._bladeRigId, 1.0, 1.0, 1.0);
            }
            if (this._slashFxId > 0) {
                SetEntityPosition(this._slashFxId, 0.85, 0.05, 0.0);
                SetSpriteFlip2D(this._slashFxId, false, false);
            }
        }

        bool onFloor = this.IsOnFloor2D();
        if (onFloor) {
            this._coyoteTimer = 0.12;
            if (this._velY < 0.0) {
                this._velY = -0.5;
            }
        } else if (this._coyoteTimer > 0.0) {
            this._coyoteTimer = this._coyoteTimer - dt;
        }

        bool jumpDown = IsActionPressed("Jump");
        bool jumpEdge = IsActionJustPressed("Jump") || (jumpDown && !this._wasJumpPressed);
        this._wasJumpPressed = jumpDown;

        if (jumpEdge && this._coyoteTimer > 0.0) {
            this._velY = this.JumpVelocity;
            this._coyoteTimer = 0.0;
            PlayAudio("audio/Jump.wav", 0.85, false);
        } else {
            this._velY = this._velY - this.Gravity * dt;
            if (this._velY < -22.0) {
                this._velY = -22.0;
            }
        }

        double vx = moveX * this.MoveSpeed;
        this.MoveAndSlide2D(vx, this._velY, dt);

        double absSpeed = vx < 0.0 ? -vx : vx;
        long motionTarget = this._bladeRigId > 0 ? this._bladeRigId : this.GetEntityId();
        MotionSetFloat(motionTarget, "SpeedX", absSpeed);

        // Blade slash combat
        bool atkDown = IsActionPressed("Attack");
        bool atkEdge = IsActionJustPressed("Attack") || (atkDown && !this._wasAttackPressed);
        this._wasAttackPressed = atkDown;

        if ((atkEdge || (atkDown && this._attackCooldown <= 0.0)) && this._attackCooldown <= 0.0) {
            this.PerformSlash(motionTarget);
        }

        // Smooth camera target follow
        double px = this.PosX();
        double py = this.PosY();
        if (this._camId > 0) {
            SetEntityPosition(this._camId, px + this._facing * 1.15, py + 0.95, 10.0);
        }

        // Chasm fall safety respawn
        if (py < -5.2) {
            this.ApplyHazardHit();
        }
    }

    private void PerformSlash(long motionTarget) {
        this._attackCooldown = 0.28;
        this._slashFxTimer = 0.16;
        MotionFireTrigger(motionTarget, "Attack");
        PlayAudio("audio/Slash.wav", 0.90, false);
        AddCameraTrauma(0.16);

        if (this._slashFxId > 0) {
            SetSpriteColor2D(this._slashFxId, 1.0, 1.0, 1.0, 0.95);
        }

        double hitCenterX = this.PosX() + this._facing * 1.15;
        double hitCenterY = this.PosY() + 0.05;
        long hitEntity = OverlapBox2DFirst(hitCenterX, hitCenterY, 1.05, 0.80, this.GetEntityId());
        if (hitEntity > 0) {
            this.RegisterSwordHit(hitEntity);
        }
    }

    private void RegisterSwordHit(long targetEntity) {
        long extTarget = ResolveExternalEntityId(targetEntity);
        if (extTarget == this.GetEntityId()) {
            return;
        }
        if (IsInGroup(targetEntity, "Enemy") || IsInGroup(extTarget, "Enemy")) {
            this.ComboCount = this.ComboCount + 1;
            this._comboDecayTimer = 3.5;
            SetHudText("ComboText", "x" + this.IntToStr(this.ComboCount));
            SetHudVisible("ComboBadge", true);
            SaveSlot("CyberKnight_HitTarget", this.IntToStr((int)extTarget));
            EmitSignal(extTarget, "SlashDamaged");
            AddCameraTrauma(0.32);
            PlayAudio("audio/HitDrone.wav", 0.92, false);
        }
    }

    public void OnHitboxEnter(long otherEntity) {
        this.RegisterSwordHit(otherEntity);
    }

    public void OnTriggerEnter(long otherEntity) {
        long extOther = ResolveExternalEntityId(otherEntity);
        if (this._hazardId > 0 && extOther == this._hazardId) {
            this.ApplyHazardHit();
            return;
        }
        if (this._portalId > 0 && extOther == this._portalId && !this._victory) {
            this._victory = true;
            PlayAudio("audio/Victory.wav", 1.0, false);
            AddCameraTrauma(0.22);
            SetHudVisible("VictoryBanner", true);
            SetHudText("StatusBannerText", "SECTOR CLEARED — NEON RUINS LIBERATED!");
            SetHudState("Victory");
            Log("CyberKnight reached ExitPortal — Victory!");
        }
    }

    public void OnTriggerEnter2D(long otherEntity) {
        this.OnTriggerEnter(otherEntity);
    }

    private void ApplyHazardHit() {
        if (this._invulnTimer > 0.0) {
            this.SetPosition(this._spawnX, this._spawnY, 0.0);
            this._velY = 0.0;
            return;
        }
        this._invulnTimer = 0.75;
        this.CurrentHp = this.CurrentHp - 25;
        if (this.CurrentHp <= 0) {
            this.CurrentHp = this.MaxHp;
        }
        this.ComboCount = 0;
        SetHudVisible("ComboBadge", false);
        SetHudText("ComboText", "x0");
        SetHudText("HpValueText", this.IntToStr(this.CurrentHp) + " / " + this.IntToStr(this.MaxHp));
        this.RefreshHealthHudState();

        PlayAudio("audio/HitDrone.wav", 0.95, false);
        AddCameraTrauma(0.45);
        this.SetPosition(this._spawnX, this._spawnY, 0.0);
        this.SetVelocity2D(0.0, 0.0);
        this._velY = 0.0;
    }

    private void RefreshHealthHudState() {
        if (this.CurrentHp <= 35) {
            SetHudState("LowHealth");
        } else {
            SetHudState("Normal");
        }
    }

    public void OnValidate() {
        if (this.MoveSpeed < 0.5) { this.MoveSpeed = 0.5; }
        if (this.JumpVelocity < 1.0) { this.JumpVelocity = 1.0; }
        if (this.MaxHp < 10) { this.MaxHp = 10; }
    }
}
