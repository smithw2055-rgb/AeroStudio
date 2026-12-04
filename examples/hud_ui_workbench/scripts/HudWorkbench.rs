// @aero-asset guid=f88c141a-f32a-5070-a269-21c7f014888a
module AeroSample;

import Aero.UI;
import Aero.Native;

public partial class HudWorkbench : Window {
    private int _boostCount = 0;
    private float _energy = 40.0f;

    public HudWorkbench() {
        this.InitializeComponent();
        var self = this;
        if (this.BoostButton != null) {
            this.BoostButton.Click += (object s, RoutedEventArgs e) => {
                self.OnBoostClicked();
            };
        }
        if (this.ResetButton != null) {
            this.ResetButton.Click += (object s, RoutedEventArgs e) => {
                self.OnResetClicked();
            };
        }
        this.RefreshHud();
    }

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

    public void OnBoostClicked() {
        this._boostCount += 1;
        this._energy += 15.0f;
        if (this._energy > 100.0f) {
            this._energy = 100.0f;
        }
        this.RefreshHud();
    }

    public void OnResetClicked() {
        this._boostCount = 0;
        this._energy = 40.0f;
        this.RefreshHud();
    }

    private void RefreshHud() {
        string cntStr = this.IntToStr(this._boostCount);
        if (this.ScoreLabel != null) {
            this.ScoreLabel.Text = "Boost Count: " + cntStr;
        }
        if (this.EnergyBar != null) {
            this.EnergyBar.Value = this._energy;
        }
        if (this.StatusFooter != null) {
            this.StatusFooter.Text = "Updated live via RealScript (" + cntStr + " clicks)";
        }
    }
    public void OnGridGotFocus(object sender, RoutedEventArgs e) {
    }
    public void OnWindowActivated(object sender, RoutedEventArgs e) {
    }
    public void OnBoostButtonClick(object sender, RoutedEventArgs e) {
    }
}
