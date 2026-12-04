// @aero-asset guid=a1000002-0001-4000-8000-000000000002
module UiMotion;

import Aero.UI;
import Aero.Native;

public partial class Hud : Window {
    private int _pulseCount = 0;

    public Hud() {
        this.InitializeComponent();
        var self = this;
        if (this.PulseBtn != null) {
            this.PulseBtn.Click += (object s, RoutedEventArgs e) => {
                self.OnPulseClicked();
            };
        }
    }

    public void OnPulseClicked() {
        this._pulseCount += 1;
        if (this.SubLabel != null) {
            this.SubLabel.Text = "Pulse triggered";
        }
    }
}
