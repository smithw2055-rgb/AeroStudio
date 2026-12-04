// @aero-asset guid=c3000006-0001-4000-8000-000000000006
module Game3D;

import Aero.UI;
import Aero.Native;

public partial class HudWorkbench : Window {
    private float _energy = 40.0f;

    public HudWorkbench() {
        this.InitializeComponent();
        var self = this;
        if (this.BoostButton != null) {
            this.BoostButton.Click += (object s, RoutedEventArgs e) => {
                self.OnBoostClick();
            };
        }
    }

    public void OnBoostClick() {
        this._energy = this._energy >= 100.0f ? 20.0f : (this._energy + 20.0f);
        if (this.EnergyBar != null) {
            this.EnergyBar.Value = this._energy;
        }
        if (this.ScoreLabel != null) {
            this.ScoreLabel.Text = "Energy: Boosted";
        }
    }
}
