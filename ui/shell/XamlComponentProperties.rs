module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;

public partial class StudioShell {
    public string _xamlComponentScript = "";
    public string _xamlComponentProperties = "";
    private string _xamlComponentDocument = "";
    private bool _xamlComponentDefinition;
    public string _xamlComponentExposeType = "string";

    public void HostSetXamlComponentPropertyContext(string script, string props, string document, bool definition) {
        this._xamlComponentScript = script;
        this._xamlComponentProperties = props;
        this._xamlComponentDocument = document;
        this._xamlComponentDefinition = definition;
    }

    public bool IsExposedXamlComponentString(string name) {
        if (this._xamlComponentDefinition || this._xamlComponentProperties == null || this._xamlComponentProperties.Length == 0) {
            return false;
        }
        string[] props = this._xamlComponentProperties.Split("|");
        for (int i = 0; i < props.Length; i += 1) {
            if (props[i] == name) { return true; }
        }
        return false;
    }

    public void OpenXamlComponentDefaults(int elemId, string document) {
        this.DispatchCommand("xaml_open_component_defaults",
            this.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(elemId)) +
            this.EncodePayloadPair("extra.componentDocument", document));
    }

    public void AppendXamlComponentProperties(int elemId) {
        if (this._xamlComponentScript == null || this._xamlComponentScript.Length == 0 || this._xamlPropsPanel == null) {
            return;
        }
        var self = this;
        string doc = this._xamlComponentDocument;
        int id = elemId;
        this._xamlPropsPanel.AddChild(this.MakeCtxSectionTitle(this.LocText("XamlComponentPropsTitle", "Component Properties")));
        var card = this.MakeCtxCardBorder();
        var rows = new StackPanel();
        rows.Spacing = 4.0f;
        var note = new TextBlock(this._xamlComponentDefinition
            ? this.LocText("XamlComponentDefNote", "Defaults and public properties are declared in RealScript.")
            : this.LocText("XamlComponentInstNote", "Instance string overrides and bindings. Run Interactive Preview to see this compiled component."));
        note.TextWrapping = TextWrapping.Wrap;
        note.FontSize = 10.5f;
        this.BindThemeForeground(note, "Theme.TextMuted");
        rows.AddChild(note);
        if (!this._xamlComponentDefinition && this._xamlComponentProperties != null &&
            this._xamlComponentProperties.Length > 0) {
            string[] props = this._xamlComponentProperties.Split("|");
            for (int i = 0; i < props.Length; i += 1) {
                string propName = props[i];
                rows.AddChild(this.MakeBlendPropRow(elemId, propName, this.FindStagedXamlPropVal(propName, ""),
                    this.FindStagedXamlPropSource(propName)));
            }
        }
        var open = this.MakeTinyButton(this.LocText("BtnXamlOpenComponentRs", "Edit component defaults in .rs"), this._xamlComponentScript,
            "Theme.BgInput", "Theme.TextSecondary", "");
        open.Height = 24.0f;
        open.Click += (object s, RoutedEventArgs e) => { self.OpenXamlComponentDefaults(id, doc); };
        rows.AddChild(open);
        if (this._xamlComponentDefinition) {
            var exposeRow = new Grid();
            exposeRow.SetColumnDefinitions("*,Auto,*,Auto");
            exposeRow.ColumnSpacing = 3.0f;
            var nameBox = this.MakeCompactXamlTextBox("", "PropName", 11.0f);
            var typeBtn = this.MakeTinyButton(this._xamlComponentExposeType + " ▾", "Cycle exposed property type (string / bool / int / float / double / Visibility)", "Theme.BgInput", "Theme.TextSecondary", "");
            typeBtn.Height = 22.0f;
            var defBox = this.MakeCompactXamlTextBox("", "Default", 11.0f);
            typeBtn.Click += (object s, RoutedEventArgs e) => {
                string cur = self._xamlComponentExposeType;
                self._xamlComponentExposeType = cur == "string" ? "bool"
                    : (cur == "bool" ? "int"
                    : (cur == "int" ? "float"
                    : (cur == "float" ? "double"
                    : (cur == "double" ? "Visibility" : "string"))));
                typeBtn.SetContent(self._xamlComponentExposeType + " ▾");
                if (defBox.Text == null || defBox.Text.Length == 0) {
                    defBox.PlaceholderText = self._xamlComponentExposeType == "bool" ? "false"
                        : (self._xamlComponentExposeType == "Visibility" ? "Visible"
                        : (self._xamlComponentExposeType == "string" ? "Default" : "0"));
                }
            };
            var btnExpose = this.MakeTinyButton("+ Expose", "Add public property to component .rs", "Theme.AccentSubtle", "Theme.AccentHover", "");
            btnExpose.Height = 22.0f;
            btnExpose.Click += (object s, RoutedEventArgs e) => {
                string pn = nameBox.Text == null ? "" : nameBox.Text.Trim();
                if (pn.Length == 0) { return; }
                string dv = defBox.Text == null ? "" : defBox.Text;
                self.DispatchCommand("xaml_expose_component_property",
                    self.EncodePayloadPair("extra.elementId", EditorMath.IntToStr(id)) +
                    self.EncodePayloadPair("extra.componentDocument", doc) +
                    self.EncodePayloadPair("propPath", pn) +
                    self.EncodePayloadPair("extra.propType", self._xamlComponentExposeType) +
                    self.EncodePayloadPair("textPayload", dv));
            };
            UIElement.SetGridColumn(nameBox, 0);
            UIElement.SetGridColumn(typeBtn, 1);
            UIElement.SetGridColumn(defBox, 2);
            UIElement.SetGridColumn(btnExpose, 3);
            exposeRow.AddChild(nameBox);
            exposeRow.AddChild(typeBtn);
            exposeRow.AddChild(defBox);
            exposeRow.AddChild(btnExpose);
            rows.AddChild(exposeRow);
        }
        card.Child = rows;
        this._xamlPropsPanel.AddChild(card);
    }
}
