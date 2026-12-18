module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;

public class XamlInteractionRow {
    public int Id = -1;
    public string EventLabel = "";
    public string PropertyName = "";
    public string Literal = "";
    public string Target = "";
    public string SourceOnly = "";
}

public partial class StudioShell {
    public string _interactionToken = "";
    public bool _interactionClick;
    public bool _interactionDrag;
    public XamlInteractionRow[] _interactionRows;
    public XamlInteractionRow _interactionDraft;
    public string _interactionOp = "add";
    public string _interactionActionKind = "Property"; // Property | @GoToState | @PlaySound | @ControlStoryboard | @InvokeCommand
    public string _interactionSbOption = "Play";
    public ContextMenu _interactionMenu;
    public ContextMenu _interactionBehaviorMenu;
    public ContextMenu _interactionPickerMenu;

    public void HostResetInteractions(string token, bool click, bool drag) {
        if (this._interactionToken != token) {
            this._interactionDraft = null;
            this._interactionOp = "add";
            this._interactionActionKind = "Property";
            this._interactionSbOption = "Play";
            if (this._interactionMenu != null) { this._interactionMenu.IsOpen = false; }
            if (this._interactionBehaviorMenu != null) { this._interactionBehaviorMenu.IsOpen = false; }
        }
        this._interactionToken = token == null ? "" : token;
        this._interactionClick = click;
        this._interactionDrag = drag;
        this._interactionRows = new XamlInteractionRow[0];
    }

    public void HostAddInteraction(int id, string ev, string prop, string val, string target, string sourceOnly) {
        var item = new XamlInteractionRow();
        item.Id = id;
        item.EventLabel = ev;
        item.PropertyName = prop;
        item.Literal = val;
        item.Target = target;
        item.SourceOnly = sourceOnly;
        this._interactionRows.Push(item);
    }

    public void SendInteraction(string token, string op, int id, string ev, string prop, string val, string target) {
        if (token == null || token.Length == 0 || token != this._interactionToken) { return; }
        string payload = this.EncodePayloadPair("extra.interactionToken", token) +
                         this.EncodePayloadPair("extra.operation", op) +
                         this.EncodePayloadPair("extra.rowId", EditorMath.IntToStr(id)) +
                         this.EncodePayloadPair("extra.event", ev) +
                         this.EncodePayloadPair("propPath", prop) +
                         this.EncodePayloadPair("textPayload", val) +
                         this.EncodePayloadPair("extra.target", target);
        this.DispatchCommand("xaml_edit_interaction", payload);
    }

    public void SyncInteractionDraftKindFromRow(XamlInteractionRow row) {
        if (row == null) {
            this._interactionActionKind = "Property";
            this._interactionSbOption = "Play";
            return;
        }
        string p = row.PropertyName == null ? "" : row.PropertyName;
        if (p == "@GoToState" || p == "@PlaySound" || p == "@ControlStoryboard" || p == "@InvokeCommand") {
            this._interactionActionKind = p;
            if (p == "@ControlStoryboard") {
                string lit = row.Literal == null ? "" : row.Literal;
                int colon = lit.IndexOf(":");
                this._interactionSbOption = colon > 0 ? lit.Substring(0, colon) : "Play";
            }
        } else {
            this._interactionActionKind = "Property";
        }
    }

    public void AddInteractionOption(ContextMenu menu, string label, string token) {
        var self = this;
        var mi = new MenuItem(label);
        mi.Click += (object sender, RoutedEventArgs args) => {
            if (self._interactionToken != token) { return; }
            var draft = new XamlInteractionRow();
            draft.EventLabel = label;
            draft.PropertyName = "Opacity";
            draft.Literal = "0.5";
            self._interactionDraft = draft;
            self._interactionOp = "add";
            self._interactionActionKind = "Property";
            self._interactionSbOption = "Play";
            self.RebuildXamlTriggersUi();
        };
        menu.AddItem(mi);
    }

    private void AddInteractionLine(XamlInteractionRow row, string token) {
        var self = this;
        if (row.SourceOnly.Length > 0 || token.Length == 0) {
            string what = row.SourceOnly.Length > 0 ? row.SourceOnly : row.EventLabel;
            var note = new TextBlock(what + "  ·  " + this.LocText("XamlInteractionReadOnly", "read-only (XAML)"));
            note.FontSize = 11.0f;
            note.TextWrapping = TextWrapping.Wrap;
            this.BindThemeForeground(note, "Theme.TextMuted");
            this._xamlTriggersBody.AddChild(note);
            return;
        }
        bool drag = row.EventLabel == "MouseDrag" || row.EventLabel == "TranslateZoomRotate";
        var line = new Grid();
        line.SetColumnDefinitions("*,Auto,Auto");
        line.ColumnSpacing = 3.0f;
        string dest = row.Target.Length == 0 ? "" : row.Target + ".";
        string actionDesc = "";
        if (row.PropertyName == "@GoToState") { actionDesc = "GoToState(" + row.Literal + ")"; }
        else if (row.PropertyName == "@PlaySound") { actionDesc = "PlaySound(" + row.Literal + ")"; }
        else if (row.PropertyName == "@ControlStoryboard") { actionDesc = "Storyboard(" + row.Literal + ")"; }
        else if (row.PropertyName == "@InvokeCommand") { actionDesc = "Command(" + row.Literal + ")"; }
        else { actionDesc = dest + row.PropertyName + " = " + row.Literal; }
        string caption = row.EventLabel == "MouseDrag"
            ? this.LocText("XamlInteractionDragLabel", "Mouse drag") + " · " + (row.Literal == "True" ? "Bounded" : "Free")
            : (row.EventLabel == "TranslateZoomRotate"
                ? "TranslateZoomRotateBehavior"
                : row.EventLabel + " → " + actionDesc);
        var edit = this.MakeTinyButton(caption, row.EventLabel == "MouseDrag" ? this.LocText("TipXamlInteractionToggleDrag", "Toggle ConstrainToParentBounds") : caption,
            "Theme.BgInput", "Theme.TextPrimary", "");
        edit.HorizontalContentAlignment = HorizontalAlignment.Left;
        edit.ClipToBounds = true;
        edit.Click += (object sender, RoutedEventArgs args) => {
            if (row.EventLabel == "MouseDrag") {
                self.SendInteraction(token, "update", row.Id, "MouseDrag", "", row.Literal == "True" ? "False" : "True", "");
            } else if (!drag && token == self._interactionToken) {
                var copy = new XamlInteractionRow();
                copy.Id = row.Id;
                copy.EventLabel = row.EventLabel;
                copy.PropertyName = row.PropertyName;
                copy.Literal = row.Literal;
                copy.Target = row.Target;
                self._interactionDraft = copy;
                self._interactionOp = "update";
                self.SyncInteractionDraftKindFromRow(copy);
                self.RebuildXamlTriggersUi();
            }
        };
        line.AddChild(edit);
        if (!drag) {
            var append = this.MakeIconButton("add", this.LocText("TipXamlInteractionAppend", "Append action to this trigger"), "Theme.BgInput", "Theme.AccentHover", "");
            append.Click += (object sender, RoutedEventArgs args) => {
                if (token != self._interactionToken) { return; }
                var copy = new XamlInteractionRow();
                copy.Id = row.Id;
                copy.EventLabel = row.EventLabel;
                copy.PropertyName = "Opacity";
                copy.Literal = "0.5";
                copy.Target = "";
                self._interactionDraft = copy;
                self._interactionOp = "append";
                self._interactionActionKind = "Property";
                self._interactionSbOption = "Play";
                self.RebuildXamlTriggersUi();
            };
            UIElement.SetGridColumn(append, 1);
            line.AddChild(append);
        }
        var del = this.MakeIconButton("close", "Remove " + caption, "Theme.BgInput", "Theme.Danger", "");
        del.Click += (object sender, RoutedEventArgs args) => {
            self.SendInteraction(token, "remove", row.Id, "", "", "", "");
        };
        UIElement.SetGridColumn(del, 2);
        line.AddChild(del);
        this._xamlTriggersBody.AddChild(line);
    }

    public void OpenInteractionValueMenu(Button anchor, string[] options, TextBox targetBox) {
        var self = this;
        if (this._interactionPickerMenu != null) {
            this._interactionPickerMenu.IsOpen = false;
            this._interactionPickerMenu.DisposeSubtree();
        }
        var cm = new ContextMenu();
        this.PrepareCleanContextMenu(cm);
        for (int i = 0; i < options.Length; i += 1) {
            string cap = options[i];
            var mi = new MenuItem(cap);
            mi.Click += (object s, RoutedEventArgs e) => { targetBox.Text = cap; };
            cm.AddItem(mi);
        }
        this._interactionPickerMenu = cm;
        cm.PlacementTarget = anchor;
        cm.IsOpen = true;
    }

    public void AddInteractionEditor() {
        this.AddXamlDragDropEditor();
        if (this._interactionRows == null) { return; }
        var self = this;
        string token = this._interactionToken;
        if (token.Length == 0 && this._interactionRows.Length == 0) { return; }
        var bar = new Grid();
        bar.SetColumnDefinitions("*,Auto,Auto");
        bar.ColumnSpacing = 3.0f;
        var title = new TextBlock(this.LocText("XamlInteractionsTitle", "Interactions & Behaviors"));
        this.BindThemeForeground(title, "Theme.TextPrimary");
        title.FontSize = 11.5f;
        title.VerticalAlignment = VerticalAlignment.Center;
        bar.AddChild(title);
        if (token.Length > 0) {
            var add = this.MakeTinyButton(this.LocText("BtnXamlAddEvent", "+ Event"), this.LocText("TipXamlAddEvent", "Add EventTrigger / KeyTrigger"), "Theme.BgInput", "Theme.AccentHover", "");
            add.Click += (object sender, RoutedEventArgs args) => {
                if (self._interactionMenu != null) {
                    self._interactionMenu.IsOpen = false;
                    self._interactionMenu.DisposeSubtree();
                }
                var cm = new ContextMenu();
                self.PrepareCleanContextMenu(cm);
                if (self._interactionClick) { self.AddInteractionOption(cm, "Click", token); }
                self.AddInteractionOption(cm, "Loaded", token);
                self.AddInteractionOption(cm, "MouseEnter", token);
                self.AddInteractionOption(cm, "MouseLeave", token);
                self.AddInteractionOption(cm, "MouseLeftButtonDown", token);
                self.AddInteractionOption(cm, "GotFocus", token);
                cm.AddItem(new Separator());
                self.AddInteractionOption(cm, "Key.Enter", token);
                self.AddInteractionOption(cm, "Key.Escape", token);
                self.AddInteractionOption(cm, "Key.Space", token);
                self._interactionMenu = cm;
                cm.PlacementTarget = add;
                cm.IsOpen = true;
            };
            UIElement.SetGridColumn(add, 1);
            bar.AddChild(add);

            var behBtn = this.MakeDropdownButton("+ Behavior", this.LocText("TipXamlAddDrag", "Attach Behavior (MouseDrag / TranslateZoomRotate)"), "Theme.BgInput", "Theme.AccentHover");
            behBtn.Height = 20.0f;
            behBtn.Click += (object sender, RoutedEventArgs args) => {
                if (self._interactionBehaviorMenu != null) {
                    self._interactionBehaviorMenu.IsOpen = false;
                    self._interactionBehaviorMenu.DisposeSubtree();
                }
                var bm = new ContextMenu();
                self.PrepareCleanContextMenu(bm);
                if (self._interactionDrag) {
                    var miDrag = self.MakeStudioMenuItem("hand_pan", "MouseDragElementBehavior (Bounded)", "", false, false, "Theme.TextPrimary");
                    miDrag.Click += (object s2, RoutedEventArgs e2) => {
                        self.SendInteraction(token, "add", -1, "MouseDrag", "", "True", "");
                    };
                    bm.AddItem(miDrag);
                }
                var miTzr = self.MakeStudioMenuItem("rotate", "TranslateZoomRotateBehavior", "", false, false, "Theme.TextPrimary");
                miTzr.Click += (object s2, RoutedEventArgs e2) => {
                    self.SendInteraction(token, "add", -1, "TranslateZoomRotate", "", "True", "");
                };
                bm.AddItem(miTzr);
                self._interactionBehaviorMenu = bm;
                bm.PlacementTarget = behBtn;
                bm.IsOpen = true;
            };
            UIElement.SetGridColumn(behBtn, 2);
            bar.AddChild(behBtn);
        }
        this._xamlTriggersBody.AddChild(bar);
        for (int i = 0; i < this._interactionRows.Length; i += 1) {
            this.AddInteractionLine(this._interactionRows[i], token);
        }
        var draft = this._interactionDraft;
        if (draft == null || token.Length == 0) { return; }
        string op = this._interactionOp;
        string kind = this._interactionActionKind == null || this._interactionActionKind.Length == 0 ? "Property" : this._interactionActionKind;

        // Structured Action Type selector (replaces raw @GoToState / @PlaySound manual typing!)
        var kindHeader = new TextBlock(draft.EventLabel + " → Choose Action:");
        kindHeader.FontSize = 10.5f;
        this.BindThemeForeground(kindHeader, "Theme.AccentHover");
        this._xamlTriggersBody.AddChild(kindHeader);

        var kindRow = new StackPanel();
        kindRow.Orientation = Orientation.Horizontal;
        kindRow.Spacing = 2.0f;
        string[] kIds = new string[5]; kIds[0] = "Property"; kIds[1] = "@GoToState"; kIds[2] = "@PlaySound"; kIds[3] = "@ControlStoryboard"; kIds[4] = "@InvokeCommand";
        string[] kLbl = new string[5]; kLbl[0] = "Property"; kLbl[1] = "State"; kLbl[2] = "Sound"; kLbl[3] = "Storyboard"; kLbl[4] = "Command";
        for (int ki = 0; ki < 5; ki += 1) {
            string capK = kIds[ki];
            bool on = (kind == capK);
            var kb = this.MakeTinyButton(kLbl[ki], capK, on ? "Theme.BgToggleActive" : "Theme.BgInput", on ? "Theme.TextPrimary" : "Theme.TextMuted", "");
            kb.Height = 19.0f;
            kb.Padding = new Thickness(4.0f, 0.0f, 4.0f, 0.0f);
            this.StyleRestrainedTogglePill(kb, on, false);
            kb.Click += (object s, RoutedEventArgs e) => {
                self._interactionActionKind = capK;
                if (capK == "Property") {
                    if (draft.PropertyName.StartsWith("@")) { draft.PropertyName = "Opacity"; draft.Literal = "0.5"; }
                } else if (capK == "@GoToState") {
                    draft.PropertyName = capK;
                    draft.Literal = (self._xamlStateNames != null && self._xamlStateNames.Length > 0) ? self._xamlStateNames[0] : "MouseOver";
                } else if (capK == "@PlaySound") {
                    draft.PropertyName = capK;
                    draft.Literal = "audio/click.wav";
                } else if (capK == "@ControlStoryboard") {
                    draft.PropertyName = capK;
                    string sbNm = (self._xamlSbName != null && self._xamlSbName.Length > 0) ? self._xamlSbName : "IntroStoryboard";
                    draft.Literal = self._interactionSbOption + ":" + sbNm;
                } else if (capK == "@InvokeCommand") {
                    draft.PropertyName = capK;
                    draft.Literal = "OnClickCommand";
                }
                self.RebuildXamlTriggersUi();
            };
            kindRow.AddChild(kb);
        }
        this._xamlTriggersBody.AddChild(kindRow);

        TextBox propBox = null;
        TextBox valueBox = null;
        TextBox targetBox = null;

        if (kind == "Property") {
            var fields = new Grid();
            fields.SetColumnDefinitions("*,Auto,*");
            fields.ColumnSpacing = 3.0f;
            string initProp = (draft.PropertyName != null && !draft.PropertyName.StartsWith("@")) ? draft.PropertyName : "Opacity";
            propBox = this.MakeCompactXamlTextBox(initProp, "Property", 11.5f);
            var pickProp = this.MakeTinyButton("▾", "Pick common property", "Theme.BgInput", "Theme.TextMuted", "");
            pickProp.Click += (object s, RoutedEventArgs e) => {
                string[] props = "Opacity|Visibility|IsEnabled|Text|Content|Background|Foreground|BorderBrush|Width|Height".Split("|");
                self.OpenInteractionValueMenu(pickProp, props, propBox);
            };
            valueBox = this.MakeCompactXamlTextBox(draft.Literal, "Value (e.g. 0.5 / Collapsed / #FF3B82F6)", 11.5f);
            fields.AddChild(propBox);
            UIElement.SetGridColumn(pickProp, 1);
            fields.AddChild(pickProp);
            UIElement.SetGridColumn(valueBox, 2);
            fields.AddChild(valueBox);
            this._xamlTriggersBody.AddChild(fields);
        } else if (kind == "@GoToState") {
            var rowSt = new Grid();
            rowSt.SetColumnDefinitions("*,Auto");
            rowSt.ColumnSpacing = 3.0f;
            valueBox = this.MakeCompactXamlTextBox(draft.Literal, "VisualState Name", 11.5f);
            var pickSt = this.MakeTinyButton("▾", "Pick VisualState", "Theme.BgInput", "Theme.TextMuted", "");
            pickSt.Click += (object s, RoutedEventArgs e) => {
                string[] stOpts = (self._xamlStateNames != null && self._xamlStateNames.Length > 0)
                    ? self._xamlStateNames
                    : "Normal|MouseOver|Pressed|Disabled".Split("|");
                self.OpenInteractionValueMenu(pickSt, stOpts, valueBox);
            };
            rowSt.AddChild(valueBox);
            UIElement.SetGridColumn(pickSt, 1);
            rowSt.AddChild(pickSt);
            this._xamlTriggersBody.AddChild(rowSt);
        } else if (kind == "@ControlStoryboard") {
            var rowSb = new Grid();
            rowSb.SetColumnDefinitions("Auto,*");
            rowSb.ColumnSpacing = 3.0f;
            string rawLit = draft.Literal == null ? "" : draft.Literal;
            int colIdx = rawLit.IndexOf(":");
            string sbKey = colIdx >= 0 ? rawLit.Substring(colIdx + 1) : rawLit;
            var optBtn = this.MakeTinyButton(this._interactionSbOption + " ▾", "Cycle Play / Stop / Pause / Resume", "Theme.BgInput", "Theme.AccentHover", "");
            optBtn.Click += (object s, RoutedEventArgs e) => {
                self._interactionSbOption = self._interactionSbOption == "Play" ? "Stop"
                    : (self._interactionSbOption == "Stop" ? "Pause"
                    : (self._interactionSbOption == "Pause" ? "Resume" : "Play"));
                optBtn.SetContent(self._interactionSbOption + " ▾");
            };
            valueBox = this.MakeCompactXamlTextBox(sbKey, "Storyboard Key", 11.5f);
            rowSb.AddChild(optBtn);
            UIElement.SetGridColumn(valueBox, 1);
            rowSb.AddChild(valueBox);
            this._xamlTriggersBody.AddChild(rowSb);
        } else if (kind == "@PlaySound") {
            valueBox = this.MakeCompactXamlTextBox(draft.Literal, "Sound Path (e.g. audio/click.wav)", 11.5f);
            this._xamlTriggersBody.AddChild(valueBox);
        } else {
            valueBox = this.MakeCompactXamlTextBox(draft.Literal, "Command Binding (e.g. ConfirmCommand)", 11.5f);
            this._xamlTriggersBody.AddChild(valueBox);
        }

        var actions = new Grid();
        actions.SetColumnDefinitions("*,Auto,Auto");
        actions.ColumnSpacing = 3.0f;
        targetBox = this.MakeCompactXamlTextBox(draft.Target, kind == "Property" ? "Target x:Name (self)" : "(optional)", 11.5f);
        targetBox.IsEnabled = (kind == "Property");
        actions.AddChild(targetBox);
        string verb = op == "add" ? "Add" : (op == "append" ? "Append" : "Apply");
        var apply = this.MakeTinyButton(verb, verb + " action", "Theme.AccentSubtle", "Theme.AccentHover", "");
        apply.Click += (object sender, RoutedEventArgs args) => {
            string finalProp = kind == "Property" ? (propBox != null ? propBox.Text.Trim() : "Opacity") : kind;
            string rawVal = valueBox != null ? valueBox.Text.Trim() : "";
            string finalVal = kind == "@ControlStoryboard" ? (self._interactionSbOption + ":" + rawVal) : rawVal;
            string finalTarget = (kind == "Property" && targetBox != null) ? targetBox.Text.Trim() : "";
            self.SendInteraction(token, op, draft.Id, draft.EventLabel, finalProp, finalVal, finalTarget);
        };
        UIElement.SetGridColumn(apply, 1);
        actions.AddChild(apply);
        var cancel = this.MakeIconButton("close", "Cancel edit", "Theme.BgInput", "Theme.TextMuted", "");
        cancel.Click += (object sender, RoutedEventArgs args) => {
            self._interactionDraft = null;
            self.RebuildXamlTriggersUi();
        };
        UIElement.SetGridColumn(cancel, 2);
        actions.AddChild(cancel);
        this._xamlTriggersBody.AddChild(actions);
    }
}
