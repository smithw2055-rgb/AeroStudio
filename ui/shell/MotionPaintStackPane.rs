module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;

public partial class StudioShell {
    internal TextBlock _motionPaintError;
    internal TextBox _motionPaintColorBox;
    internal TextBox _motionPaintOpacityBox;
    internal TextBox _motionPaintWidthBox;
    internal TextBox _motionPaintCoordsBox;
    internal TextBox _motionPaintStopsBox;
    internal Button _motionPaintTypeButton;
    internal Button _motionPaintStrokeButton;
    internal Button _motionPaintEnabledButton;
    internal int _motionPaintNode = 0;
    internal int _motionPaintLayer = -1;
    internal int _motionPaintStyle = 1;
    internal bool _motionPaintStroke = false;
    internal bool _motionPaintEnabled = true;

    internal void AddMotionPaintStackMenu(ContextMenu menu, int node, float x, float y) {
        if (this._motionStageMode != "design") { return; }
        var self = this;
        var item = this.MakeStudioMenuItem("pen", "Paint Layers and Gradients…", "", false, false, "Theme.AccentHover");
        item.Click += (object s, RoutedEventArgs e) => {
            self.DispatchCommand("motion_paint_stack_open", self.EncodePayloadPair("extra.nodeIndex",EditorMath.IntToStr(node)));
        };
        menu.AddItem(item);
    }

    internal string MotionPaintAnchorPayload(int index) {
        return this.EncodePayloadPair("extra.nodeIndex",EditorMath.IntToStr(this._motionPaintNode)) +
            this.EncodePayloadPair("extra.paintIndex",EditorMath.IntToStr(index));
    }

    internal string MotionPaintTypeLabel() {
        if (this._motionPaintStyle == 1) { return "Solid"; }
        if (this._motionPaintStyle == 2) { return "Linear"; }
        if (this._motionPaintStyle == 3) { return "Radial"; }
        return "Imported effect";
    }

    internal void UpdateMotionPaintTypeButtons() {
        this._motionPaintTypeButton.SetContent(this.MotionPaintTypeLabel());
        this._motionPaintStrokeButton.SetContent(this._motionPaintStroke ? "Stroke" : "Fill");
        this._motionPaintEnabledButton.SetContent(this._motionPaintEnabled ? "Enabled" : "Disabled");
        this._motionPaintStopsBox.IsEnabled = this._motionPaintStyle == 2 || this._motionPaintStyle == 3;
        this._motionPaintCoordsBox.IsEnabled = this._motionPaintStopsBox.IsEnabled;
        this._motionPaintColorBox.IsEnabled = this._motionPaintStyle == 1;
        this._motionPaintWidthBox.IsEnabled = this._motionPaintStroke;
    }

    internal TextBox MakeMotionPaintField(StackPanel lay, string label, string value) {
        var l = new TextBlock(label);
        this.BindThemeForeground(l,"Theme.TextSecondary");
        lay.AddChild(l);
        var box = new TextBox();
        this.StyleStudioTextBox(box);
        box.Text = value;
        box.Height = 25.0f;
        lay.AddChild(box);
        return box;
    }

    public void HostMotionPaintStackError(string message) {
        if (this._motionPaintError != null) { this._motionPaintError.Text = message; }
    }

    public void HostEditMotionPaintStack(int node, int index, int total, int style, bool stroke,
        bool enabled, string argb, string opacity, string width, string coordinates, string stops) {
        var self = this;
        this._motionPaintNode = node; this._motionPaintLayer = index; this._motionPaintStyle = style;
        this._motionPaintStroke = stroke; this._motionPaintEnabled = enabled;
        var card = new Border();
        card.Width = 488.0f;
        card.Padding = new Thickness(15.0f);
        card.CornerRadius = new CornerRadius(8.0f);
        card.BorderThickness = new Thickness(1.0f);
        this.BindThemeBackground(card,"Theme.BgCard");
        this.BindThemeBorder(card,"Theme.BorderFocus");
        var lay = new StackPanel();
        lay.Spacing = 5.0f;
        var title = new TextBlock("Paint Layers and Gradients");
        title.FontSize = 14.0f;
        title.FontWeight = "Bold";
        this.BindThemeForeground(title,"Theme.TextPrimary");
        lay.AddChild(title);

        var layerBar = new StackPanel();
        layerBar.Orientation = Orientation.Horizontal; layerBar.Spacing = 5.0f;
        var prev = this.MakeMiniButton("‹", "Previous layer", "Theme.BgInput", "Theme.TextPrimary", "");
        var next = this.MakeMiniButton("›", "Next layer", "Theme.BgInput", "Theme.TextPrimary", "");
        var add = this.MakeMiniButton("New layer", "", "Theme.BgInput", "Theme.TextPrimary", "");
        prev.IsEnabled = total > 0 && index != 0;
        next.IsEnabled = index >= 0 && index + 1 < total;
        prev.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("motion_paint_stack_open", self.MotionPaintAnchorPayload(index < 0 ? total-1 : index-1)); };
        next.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("motion_paint_stack_open", self.MotionPaintAnchorPayload(index+1)); };
        add.Click += (object s, RoutedEventArgs e) => { self.DispatchCommand("motion_paint_stack_open", self.MotionPaintAnchorPayload(-1)); };
        var count = new TextBlock(index<0 ? "New paint" : "Layer " + EditorMath.IntToStr(index+1) + " / " + EditorMath.IntToStr(total));
        this.BindThemeForeground(count,"Theme.TextPrimary");
        layerBar.AddChild(prev); layerBar.AddChild(count); layerBar.AddChild(next); layerBar.AddChild(add);
        lay.AddChild(layerBar);

        var opts = new StackPanel();
        opts.Orientation = Orientation.Horizontal; opts.Spacing = 5.0f;
        this._motionPaintTypeButton = this.MakeMiniButton("", "Cycle Solid, Linear, Radial", "Theme.BgInput", "Theme.TextPrimary", "");
        this._motionPaintStrokeButton = this.MakeMiniButton("", "Toggle fill or stroke", "Theme.BgInput", "Theme.TextPrimary", "");
        this._motionPaintEnabledButton = this.MakeMiniButton("", "Toggle paint visibility", "Theme.BgInput", "Theme.TextPrimary", "");
        this._motionPaintTypeButton.Click += (object s, RoutedEventArgs e) => {
            if (self._motionPaintStyle <= 3) { self._motionPaintStyle = self._motionPaintStyle == 3 ? 1 : self._motionPaintStyle + 1; }
            self.UpdateMotionPaintTypeButtons();
        };
        this._motionPaintStrokeButton.Click += (object s, RoutedEventArgs e) => {
            self._motionPaintStroke = !self._motionPaintStroke; self.UpdateMotionPaintTypeButtons();
        };
        this._motionPaintEnabledButton.Click += (object s, RoutedEventArgs e) => {
            self._motionPaintEnabled = !self._motionPaintEnabled; self.UpdateMotionPaintTypeButtons();
        };
        opts.AddChild(this._motionPaintTypeButton); opts.AddChild(this._motionPaintStrokeButton);
        opts.AddChild(this._motionPaintEnabledButton); lay.AddChild(opts);
        this._motionPaintColorBox = this.MakeMotionPaintField(lay,"Solid color (#RRGGBB or #AARRGGBB)",argb);
        this._motionPaintOpacityBox = this.MakeMotionPaintField(lay,"Opacity (0 to 1)",opacity);
        this._motionPaintWidthBox = this.MakeMotionPaintField(lay,"Stroke width",width);
        this._motionPaintCoordsBox = this.MakeMotionPaintField(lay,"Gradient in shape coordinates (x0,y0,x1,y1)",coordinates);
        this._motionPaintStopsBox = this.MakeMotionPaintField(lay,"Gradient stops (0:#AARRGGBB;1:#AARRGGBB)",stops);
        this._motionPaintError = new TextBlock("");
        this.BindThemeForeground(this._motionPaintError,"Theme.Danger");
        this._motionPaintError.TextWrapping = TextWrapping.Wrap;
        lay.AddChild(this._motionPaintError);
        var actions = new StackPanel();
        actions.Orientation = Orientation.Horizontal; actions.Spacing = 5.0f;
        var lower = this.MakeMiniButton("Move back", "", "Theme.BgInput", "Theme.TextPrimary", "");
        var raise = this.MakeMiniButton("Move front", "", "Theme.BgInput", "Theme.TextPrimary", "");
        var remove = this.MakeMiniButton("Remove", "", "Theme.BgInput", "Theme.Danger", "");
        var close = this.MakeMiniButton("Close", "", "Theme.BgInput", "Theme.TextSecondary", "");
        var apply = this.MakeMiniButton("Apply", "", "Theme.Accent", "Theme.TextOnAccent", "");
        lower.IsEnabled = index > 0; raise.IsEnabled = index >= 0 && index+1 < total;
        remove.IsEnabled = index >= 0; apply.IsEnabled = style <= 3;
        lower.Click += (object s, RoutedEventArgs e) => { self.MotionPaintStackAction("motion_paint_stack_move","-1"); };
        raise.Click += (object s, RoutedEventArgs e) => { self.MotionPaintStackAction("motion_paint_stack_move","1"); };
        remove.Click += (object s, RoutedEventArgs e) => { self.MotionPaintStackAction("motion_paint_stack_remove","0"); };
        close.Click += (object s, RoutedEventArgs e) => { self.CloseStudioModal("motion_paint_stack"); };
        apply.Click += (object s, RoutedEventArgs e) => { self.ApplyMotionPaintStack(); };
        actions.AddChild(lower); actions.AddChild(raise); actions.AddChild(remove);
        actions.AddChild(close); actions.AddChild(apply); lay.AddChild(actions);
        card.Child = lay;
        this.UpdateMotionPaintTypeButtons();
        this.ShowStudioModal("motion_paint_stack",card,null,true);
    }

    internal void MotionPaintStackAction(string cmd, string direction) {
        this.DispatchCommand(cmd,this.MotionPaintAnchorPayload(this._motionPaintLayer)+
            this.EncodePayloadPair("extra.refreshPaintUi","1")+this.EncodePayloadPair("extra.direction",direction));
    }

    internal void ApplyMotionPaintStack() {
        string pack = this.MotionPaintAnchorPayload(this._motionPaintLayer) +
            this.EncodePayloadPair("extra.refreshPaintUi","1") +
            this.EncodePayloadPair("extra.style",EditorMath.IntToStr(this._motionPaintStyle)) +
            this.EncodePayloadPair("extra.stroke",this._motionPaintStroke ? "1" : "0") +
            this.EncodePayloadPair("extra.enabled",this._motionPaintEnabled ? "1" : "0") +
            this.EncodePayloadPair("extra.argb",this._motionPaintColorBox.Text) +
            this.EncodePayloadPair("extra.opacity",this._motionPaintOpacityBox.Text) +
            this.EncodePayloadPair("extra.width",this._motionPaintWidthBox.Text) +
            this.EncodePayloadPair("extra.coords",this._motionPaintCoordsBox.Text) +
            this.EncodePayloadPair("extra.stops",this._motionPaintStopsBox.Text);
        this.DispatchCommand("motion_paint_stack_apply",pack);
    }
}
