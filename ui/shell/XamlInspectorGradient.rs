module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;
import RealScript.Math;

public partial class StudioShell {
    public string[] _xamlInspectorGradientProps;
    public string[] _xamlInspectorGradientStates;
    public string[] _xamlInspectorGradientTokens;
    public string[] _xamlInspectorGradientSpecs;
    public float[] _xamlInspectorGradientAngles;
    public bool[] _xamlInspectorGradientAxis;
    public string _xamlInspectorGradientToken = "";
    public string _xamlInspectorGradientState = "";
    public bool _xamlInspectorGradientCanRotate;
    public float _xamlInspectorGradientOriginalAngle;
    public float _xamlInspectorGradientDragX;
    public float[] _xamlInspectorGradientOriginalOffsets;
    public string[] _xamlInspectorGradientOriginalColors;
    public Button _xamlInspectorGradientApply;

    public void HostClearXamlInspectorGradientStates() {
        this._xamlInspectorGradientProps = new string[0];
        this._xamlInspectorGradientStates = new string[0];
        this._xamlInspectorGradientTokens = new string[0];
        this._xamlInspectorGradientSpecs = new string[0];
        this._xamlInspectorGradientAngles = new float[0];
        this._xamlInspectorGradientAxis = new bool[0];
    }

    public void HostAddXamlInspectorGradientState(string prop, string status, string token, float axisAngle, bool axis, string stops) {
        this._xamlInspectorGradientProps.Push(prop); this._xamlInspectorGradientStates.Push(status);
        this._xamlInspectorGradientTokens.Push(token); this._xamlInspectorGradientSpecs.Push(stops);
        this._xamlInspectorGradientAngles.Push(axisAngle); this._xamlInspectorGradientAxis.Push(axis);
    }

    public void LoadXamlInspectorGradientSlot(string prop) {
        int index = -1;
        if (this._xamlInspectorGradientProps != null) {
            for (int i = 0; i < this._xamlInspectorGradientProps.Length; i += 1) {
                if (this._xamlInspectorGradientProps[i] == prop) { index = i; }
            }
        }
        string status = index < 0 ? "unavailable" : this._xamlInspectorGradientStates[index];
        string token = index < 0 ? "" : this._xamlInspectorGradientTokens[index];
        bool reset = token != this._xamlInspectorGradientToken || status != this._xamlInspectorGradientState;
        this._xamlInspectorGradientToken = token;
        this._xamlInspectorGradientState = status;
        this._xamlInspectorGradientCanRotate = index >= 0 && this._xamlInspectorGradientAxis[index];
        if (status == "edit") { this._xamlInspBrushMode = "Linear"; }
        else if (status == "readonly") {
            string value = this.FindStagedXamlPropVal(prop, "").Trim();
            this._xamlInspBrushMode = value.StartsWith("{StaticResource") || value.StartsWith("{DynamicResource") ? "Resource" : "Read-only";
        }
        else if (status != "create" && (this._xamlInspBrushMode == "Linear" || this._xamlInspBrushMode == "Read-only")) {
            this._xamlInspBrushMode = this.FindStagedXamlPropVal(prop, "").StartsWith("{") ? "Resource" : "Solid";
        } else if (status == "create" && reset) {
            this._xamlInspBrushMode = "Solid";
        }
        if (!reset) { return; }
        if (this._xamlGradStopDragging && this._xamlGradPreviewBar != null) { this._xamlGradPreviewBar.ReleaseMouseCapture(); }
        this._xamlGradStopDragging = false;
        if (this._xamlEyedropperActive && this._xamlEyedropperMode == "grad_stop") { this.CancelXamlColorEyedropper(); }
        this._xamlGradStopOffsets = new float[0];
        this._xamlGradStopColors = new string[0];
        this._xamlInspectorGradientOriginalOffsets = new float[0];
        this._xamlInspectorGradientOriginalColors = new string[0];
        this._xamlGradSelectedStop = 0;
        this._xamlGradAngleDeg = status == "edit" ? this._xamlInspectorGradientAngles[index] : 90.0f;
        this._xamlInspectorGradientOriginalAngle = this._xamlGradAngleDeg;
        if (status == "edit") {
            string[] items = this._xamlInspectorGradientSpecs[index].Split(";");
            for (int i = 0; i < items.Length; i += 1) {
                string item = items[i];
                int colon = item.IndexOf(":");
                if (colon <= 0 || colon + 1 >= item.Length) { continue; }
                float offset = ParseUtil.ParseFloat(item.Substring(0, colon).Trim(), 0.0f);
                string color = item.Substring(colon + 1);
                this._xamlGradStopOffsets.Push(offset);
                this._xamlGradStopColors.Push(color);
                this._xamlInspectorGradientOriginalOffsets.Push(offset);
                this._xamlInspectorGradientOriginalColors.Push(color);
            }
        }
    }

    public void ApplyXamlInspectorGradient(int elem, string prop, string token, string action) {
        this.LoadXamlInspectorGradientSlot(this._xamlInspBrushTarget);
        if (prop != this._xamlInspBrushTarget || token.Length == 0 || token != this._xamlInspectorGradientToken ||
            action != this._xamlInspectorGradientState || (action != "edit" && action != "create")) { return; }
        string stops = "";
        string angle = "";
        if (action == "edit") {
            if (this._xamlGradStopOffsets.Length != this._xamlInspectorGradientOriginalOffsets.Length) { return; }
            for (int i = 0; i < this._xamlGradStopOffsets.Length; i += 1) {
                if (i > 0) { stops += ";"; }
                stops += this._xamlGradStopOffsets[i] == this._xamlInspectorGradientOriginalOffsets[i] ? "*" : this.FloatToStr(this._xamlGradStopOffsets[i]);
                stops += ":";
                stops += this._xamlGradStopColors[i] == this._xamlInspectorGradientOriginalColors[i] ? "*" : this._xamlGradStopColors[i];
            }
            if (this._xamlInspectorGradientCanRotate && this._xamlGradAngleDeg != this._xamlInspectorGradientOriginalAngle) {
                angle = this.FloatToStr(this._xamlGradAngleDeg);
            }
        } else {
            stops = this.FormatSortedGradientStopsSpec();
            angle = this.FloatToStr(this._xamlGradAngleDeg);
        }
        string payload = this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(elem)) +
                         this.EncodePayloadPair("propPath", prop) +
                         this.EncodePayloadPair("extra.gradientToken", token) +
                         this.EncodePayloadPair("extra.gradientAction", action) +
                         this.EncodePayloadPair("extra.angleDeg", angle) +
                         this.EncodePayloadPair("extra.stopsSpec", stops) + this.BuildVsmRecordingExtraPayload();
        this.DispatchCommand("xaml_set_gradient_brush", payload);
    }
}
