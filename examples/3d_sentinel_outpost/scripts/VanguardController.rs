// @aero-asset guid=d3b43000-0001-4000-8000-000000000041
module SentinelOutpost;

import Aero.Engine;
import Aero.Behavior;

public class VanguardController : Behavior {
    public double MoveSpeed = 6.8;
    public double SprintMultiplier = 1.45;
    public double JumpVelocity = 8.6;
    public double Gravity = 20.0;
    public int MaxShield = 100;
    public int CurrentShield = 100;
    public int EnergyAmmo = 100;

    private double _velY = 0.0;
    private double _yawDeg = 0.0;
    private double _pitchDeg = -14.0;
    private double _coyoteTimer = 0.0;
    private double _shootCooldown = 0.0;
    private double _slashCooldown = 0.0;
    private double _actionAnimTimer = 0.0;
    private double _energyRegenAccum = 0.0;
    private double _combatAlertTimer = 0.0;
    private double _bladeGlowTimer = 0.0;
    private double _spawnX = 0.0;
    private double _spawnY = 0.92;
    private double _spawnZ = 4.5;

    private bool _wasJumpPressed = false;
    private bool _wasShootPressed = false;
    private bool _wasSlashPressed = false;
    private bool _victory = false;
    private bool _jetpackActive = false;
    private int _zoneStage = 0;
    private string _activeLocoClip = "Idle";

    private long _camId = 0;
    private long _bladeId = 0;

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

    private double WrapRad(double a) {
        while (a > 3.14159265) { a = a - 6.28318530; }
        while (a < -3.14159265) { a = a + 6.28318530; }
        return a;
    }

    private double SinRad(double a) {
        double x = this.WrapRad(a);
        double x2 = x * x;
        return x * (1.0 - x2 / 6.0 + (x2 * x2) / 120.0 - (x2 * x2 * x2) / 5040.0);
    }

    private double CosRad(double a) {
        return this.SinRad(a + 1.57079632);
    }

    private double ApproxSqrt(double v) {
        if (v <= 0.000001) { return 0.0; }
        double g = v > 1.0 ? v * 0.5 : 1.0;
        g = 0.5 * (g + v / g);
        g = 0.5 * (g + v / g);
        g = 0.5 * (g + v / g);
        g = 0.5 * (g + v / g);
        return g;
    }

    public void OnStart() {
        long selfId = this.GetEntityId();
        AddToGroup(selfId, "Player");

        this._spawnX = this.PosX();
        this._spawnY = this.PosY();
        this._spawnZ = this.PosZ();
        this.CurrentShield = this.MaxShield;
        this.EnergyAmmo = 100;

        this._camId = FindEntityByUniqueName("MainCam3D");
        this._bladeId = FindEntityByUniqueName("HeroPulseBlade");
        if (this._bladeId > 0) {
            SetParent(this._bladeId, 0);
        }

        BakeNavMesh3D(0.50, 0.45);

        SaveSlot("Sentinel_GateUnlocked", "0");
        SaveSlot("Sentinel_BridgeActive", "0");
        SaveSlot("Sentinel_HitTarget", "");
        SaveSlot("Sentinel_PlayerHit", "");
        SaveSlot("Sentinel_CoreSecured", "0");
        SaveSlot("Sentinel_Kills", "0");

        SetHudText("HpValueText", this.IntToStr(this.CurrentShield) + " / " + this.IntToStr(this.MaxShield));
        SetHudText("EnergyValueText", this.IntToStr(this.EnergyAmmo) + "%");
        SetHudText("ObjectiveText", "ZONE A: OVERRIDE HOLO-TERMINAL OR ADVANCE TO CONDUIT");
        SetHudText("ThreatStatusText", "SENTINELS: PATROL");
        SetHudVisible("VictoryBanner", false);
        SetHudState("Normal");
        this.SetParticleEmitting3D(false);
        Log("VanguardHero deployed at Sentinel Outpost Landing Pad");
    }

    private void TickTimersAndRecharge(double dt) {
        string incomingHit = LoadSlot("Sentinel_PlayerHit");
        if (incomingHit != "") {
            SaveSlot("Sentinel_PlayerHit", "");
            int dmg = this.ParsePositiveInt(incomingHit);
            if (dmg > 0) {
                this.ApplyShieldDamage(dmg);
            }
        }

        if (this._shootCooldown > 0.0) { this._shootCooldown = this._shootCooldown - dt; }
        if (this._slashCooldown > 0.0) { this._slashCooldown = this._slashCooldown - dt; }
        if (this._actionAnimTimer > 0.0) { this._actionAnimTimer = this._actionAnimTimer - dt; }
        if (this._bladeGlowTimer > 0.0) {
            this._bladeGlowTimer = this._bladeGlowTimer - dt;
            if (this._bladeGlowTimer <= 0.0 && this._bladeId > 0) {
                SetLightIntensity3D(this._bladeId, 1.25);
            }
        }
        if (this._combatAlertTimer > 0.0) {
            this._combatAlertTimer = this._combatAlertTimer - dt;
            if (this._combatAlertTimer <= 0.0) {
                this.RefreshHudVisualState();
            }
        }

        if (this.EnergyAmmo < 100) {
            this._energyRegenAccum = this._energyRegenAccum + dt * 8.0;
            if (this._energyRegenAccum >= 1.0) {
                int gain = (int)this._energyRegenAccum;
                this._energyRegenAccum = this._energyRegenAccum - (double)gain;
                this.EnergyAmmo = this.EnergyAmmo + gain;
                if (this.EnergyAmmo > 100) { this.EnergyAmmo = 100; }
                SetHudText("EnergyValueText", this.IntToStr(this.EnergyAmmo) + "%");
            }
        }
    }

    private void UpdateCameraOrbit(double dt) {
        double mdx = GetMouseDeltaX();
        double mdy = GetMouseDeltaY();
        double camTurn = 0.0;
        if (IsActionPressed("CamLeft")) { camTurn = camTurn + 95.0 * dt; }
        if (IsActionPressed("CamRight")) { camTurn = camTurn - 95.0 * dt; }
        this._yawDeg = this._yawDeg - mdx * 0.18 + camTurn;
        this._pitchDeg = this._pitchDeg - mdy * 0.12;
        if (this._pitchDeg < -55.0) { this._pitchDeg = -55.0; }
        if (this._pitchDeg > 15.0) { this._pitchDeg = 15.0; }
        if (this._camId > 0) {
            SetEntityRotation(this._camId, this._pitchDeg, this._yawDeg, 0.0);
        }
    }

    private double ReadInputMoveX() {
        double moveX = GetAxis2DX("MoveX");
        if (moveX > -0.01 && moveX < 0.01) {
            if (IsActionPressed("MoveRight")) { moveX = moveX + 1.0; }
            if (IsActionPressed("MoveLeft")) { moveX = moveX - 1.0; }
        }
        return moveX;
    }

    private double ReadInputMoveZ() {
        double moveZ = GetAxis2DX("MoveZ");
        if (moveZ > -0.01 && moveZ < 0.01) {
            double axisZY = GetAxis2DY("MoveZ");
            if (axisZY < -0.01 || axisZY > 0.01) {
                return axisZY;
            }
            if (IsActionPressed("MoveBack")) { moveZ = moveZ + 1.0; }
            if (IsActionPressed("MoveForward")) { moveZ = moveZ - 1.0; }
        }
        return moveZ;
    }

    private void StepLocomotion3D(double dt) {
        double moveX = this.ReadInputMoveX();
        double moveZ = this.ReadInputMoveZ();

        double inputLen = this.ApproxSqrt(moveX * moveX + moveZ * moveZ);
        if (inputLen > 1.0) {
            moveX = moveX / inputLen;
            moveZ = moveZ / inputLen;
            inputLen = 1.0;
        }

        double yawRad = this._yawDeg * 0.01745329;
        double cosY = this.CosRad(yawRad);
        double sinY = this.SinRad(yawRad);
        double dirX = moveX * cosY + moveZ * sinY;
        double dirZ = -moveX * sinY + moveZ * cosY;

        bool sprinting = IsActionPressed("Sprint") && inputLen > 0.05;
        double activeSpeed = sprinting ? (this.MoveSpeed * this.SprintMultiplier) : this.MoveSpeed;

        bool onFloor = this.IsOnFloor3D();
        if (onFloor) {
            this._coyoteTimer = 0.12;
            if (this._velY < 0.0) { this._velY = -0.6; }
        } else if (this._coyoteTimer > 0.0) {
            this._coyoteTimer = this._coyoteTimer - dt;
        }

        bool jumpDown = IsActionPressed("Jump");
        bool jumpEdge = IsActionJustPressed("Jump") || (jumpDown && !this._wasJumpPressed);
        this._wasJumpPressed = jumpDown;

        if (jumpEdge && this._coyoteTimer > 0.0) {
            this._velY = this.JumpVelocity;
            this._coyoteTimer = 0.0;
            onFloor = false;
            this._activeLocoClip = "Jump";
            this.CrossFadeAnim3D("Jump", 0.12, false);
        } else {
            this._velY = this._velY - this.Gravity * dt;
            if (this._velY < -26.0) { this._velY = -26.0; }
        }

        this.MoveAndSlide3D(dirX * activeSpeed, this._velY, dirZ * activeSpeed, dt);

        bool wantJetpack = (!onFloor) || sprinting;
        if (wantJetpack != this._jetpackActive) {
            this._jetpackActive = wantJetpack;
            this.SetParticleEmitting3D(wantJetpack);
        }

        if (inputLen > 0.08) {
            this.LookAt3D(this.PosX() + dirX * 4.0, this.PosY(), this.PosZ() + dirZ * 4.0);
        }

        if (this._actionAnimTimer <= 0.0) {
            string desiredClip = (!onFloor) ? "Jump" : ((inputLen > 0.08) ? "Run" : "Idle");
            if (desiredClip != this._activeLocoClip) {
                this._activeLocoClip = desiredClip;
                this.CrossFadeAnim3D(desiredClip, 0.16, desiredClip != "Jump");
            }
        }
    }

    private void StepCombatAndZones() {
        bool shootDown = IsActionPressed("Shoot");
        bool shootEdge = IsActionJustPressed("Shoot") || (shootDown && !this._wasShootPressed);
        this._wasShootPressed = shootDown;
        if (shootEdge && this._shootCooldown <= 0.0) {
            this.PerformPulseShot();
        }

        bool slashDown = IsActionPressed("Slash");
        bool slashEdge = IsActionJustPressed("Slash") || (slashDown && !this._wasSlashPressed);
        this._wasSlashPressed = slashDown;
        if (slashEdge && this._slashCooldown <= 0.0) {
            this.PerformBladeSlash();
        }

        double pz = this.PosZ();
        if (this._zoneStage == 0 && pz < -3.8) {
            this._zoneStage = 1;
            if (LoadSlot("Sentinel_BridgeActive") != "1") {
                SetHudText("ObjectiveText", "ZONE B: IMPULSE GRAVITY CRATE ONTO PRESSURE PLATE");
            }
        } else if (this._zoneStage < 2 && pz < -15.2) {
            this._zoneStage = 2;
            SetHudText("ObjectiveText", "ZONE C: NEUTRALIZE SENTINELS & SECURE STARFALL CORE");
        }

        if (this.PosY() < -8.0) {
            this.SetPosition(this._spawnX, this._spawnY, this._spawnZ);
            this._velY = 0.0;
            this.ApplyShieldDamage(15);
        }
    }

    public void OnUpdate(double dt) {
        if (dt <= 0.0 || dt > 0.25) {
            dt = 1.0 / 60.0;
        }
        if (!this._victory && LoadSlot("Sentinel_CoreSecured") == "1") {
            this.OnStarfallCoreSecured();
        }
        if (this._victory) {
            return;
        }
        this.TickTimersAndRecharge(dt);
        this.UpdateCameraOrbit(dt);
        this.StepLocomotion3D(dt);
        this.StepCombatAndZones();
    }

    private void PerformPulseShot() {
        this._shootCooldown = 0.24;
        this._actionAnimTimer = 0.28;
        this._activeLocoClip = "Shoot";
        this.CrossFadeAnim3D("Shoot", 0.08, false);

        if (this.EnergyAmmo >= 4) {
            this.EnergyAmmo = this.EnergyAmmo - 4;
        } else {
            this.EnergyAmmo = 0;
        }
        SetHudText("EnergyValueText", this.IntToStr(this.EnergyAmmo) + "%");

        double px = this.PosX();
        double py = this.PosY();
        double pz = this.PosZ();
        PlayAudio3D("audio/PulseShot.wav", px, py + 0.6, pz, 0.90, 28.0);
        AddCameraTrauma(0.12);

        this._combatAlertTimer = 1.25;
        if (this.CurrentShield > 35) {
            SetHudState("CombatAlert");
        }

        double aimRad = this._yawDeg * 0.01745329;
        double fx = -this.SinRad(aimRad);
        double fz = -this.CosRad(aimRad);
        double ox = px + fx * 0.65;
        double oy = py - 0.10;
        double oz = pz + fz * 0.65;

        double hitDist = Raycast3DDistance(ox, oy, oz, fx, 0.0, fz, 32.0);
        long hitEnt = Raycast3DHitEntity(ox, oy, oz, fx, 0.0, fz, 32.0);
        if (hitEnt > 0 && hitDist >= 0.0) {
            long extHit = ResolveExternalEntityId(hitEnt);
            if (IsInGroup(hitEnt, "Props") || IsInGroup(extHit, "Props")) {
                AddImpulse3D(extHit, fx * 9.5, 1.4, fz * 9.5);
                PlayAudio3D("audio/CrateImpact.wav", GetEntityPositionX(extHit), GetEntityPositionY(extHit), GetEntityPositionZ(extHit), 0.85, 20.0);
            } else if (IsInGroup(hitEnt, "Enemy") || IsInGroup(extHit, "Enemy")) {
                SaveSlot("Sentinel_HitTarget", this.IntToStr((int)extHit));
            }
        }
    }

    private void PerformBladeSlash() {
        this._slashCooldown = 0.34;
        this._actionAnimTimer = 0.36;
        this._activeLocoClip = "Slash";
        this.CrossFadeAnim3D("Slash", 0.08, false);

        double px = this.PosX();
        double py = this.PosY();
        double pz = this.PosZ();
        PlayAudio3D("audio/BladeSlash3D.wav", px, py + 0.5, pz, 0.94, 22.0);
        AddCameraTrauma(0.18);

        if (this._bladeId > 0) {
            SetLightIntensity3D(this._bladeId, 3.20);
            this._bladeGlowTimer = 0.25;
        }

        this._combatAlertTimer = 1.25;
        if (this.CurrentShield > 35) {
            SetHudState("CombatAlert");
        }

        double faceRad = this._yawDeg * 0.01745329;
        double fx = -this.SinRad(faceRad);
        double fz = -this.CosRad(faceRad);
        long selfId = this.GetEntityId();
        long hitId = OverlapSphere3DFirst(px + fx * 1.35, py + 0.2, pz + fz * 1.35, 2.15, selfId);
        if (hitId > 0) {
            long extHit = ResolveExternalEntityId(hitId);
            if (IsInGroup(hitId, "Props") || IsInGroup(extHit, "Props")) {
                AddImpulse3D(extHit, fx * 12.0, 2.0, fz * 12.0);
                PlayAudio3D("audio/CrateImpact.wav", GetEntityPositionX(extHit), GetEntityPositionY(extHit), GetEntityPositionZ(extHit), 0.90, 20.0);
            } else if (IsInGroup(hitId, "Enemy") || IsInGroup(extHit, "Enemy")) {
                SaveSlot("Sentinel_HitTarget", this.IntToStr((int)extHit));
            }
        }
    }

    private void ApplyShieldDamage(int amount) {
        this.CurrentShield = this.CurrentShield - amount;
        if (this.CurrentShield <= 0) {
            this.CurrentShield = this.MaxShield;
            this.SetPosition(this._spawnX, this._spawnY, this._spawnZ);
            this._velY = 0.0;
        }
        SetHudText("HpValueText", this.IntToStr(this.CurrentShield) + " / " + this.IntToStr(this.MaxShield));
        AddCameraTrauma(0.24);
        this.RefreshHudVisualState();
    }

    private void RefreshHudVisualState() {
        if (this._victory) {
            SetHudState("Victory");
        } else if (this.CurrentShield <= 35) {
            SetHudState("LowShield");
        } else if (this._combatAlertTimer > 0.0) {
            SetHudState("CombatAlert");
        } else {
            SetHudState("Normal");
        }
    }

    public void OnSecurityGateUnlocked() {
        SetHudText("ObjectiveText", "GATE OVERRIDDEN — IMPULSE GRAVITY CRATE IN ZONE B");
    }

    public void OnStarfallCoreSecured() {
        if (this._victory) { return; }
        this._victory = true;
        this.SetParticleEmitting3D(false);
        SetHudText("ObjectiveText", "MISSION COMPLETE — STARFALL CORE SECURED");
        SetHudText("ThreatStatusText", "SECTOR CLEAR");
        SetHudText("StatusBannerText", "STARFALL CORE SECURED — OUTPOST LIBERATED!");
        SetHudVisible("VictoryBanner", true);
        SetHudState("Victory");
    }
}
