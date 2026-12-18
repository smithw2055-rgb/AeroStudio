int TestXamlVisualDataPanel() {
    using namespace aero_studio;
    using detail::ReadFileUtf8;
    using detail::WriteFileUtf8;
    const ScopedTempDir workspace("xaml_visual_data_panel");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) /
        "tests/unified_workbench_e2e/fixtures/ui_motion_composition", workspace.path,
        std::filesystem::copy_options::recursive, ec);
    CHECK_TRUE(!ec);
    const auto root = std::filesystem::weakly_canonical(workspace.path, ec);
    CHECK_TRUE(!ec);
    const auto a = root / "ui/left/Same.xaml";
    const auto b = root / "ui/right/Same.xaml";
    const auto shared = root / "sampledata/Default.json";
    const auto authored = root / "ui/SampleData/ui/left/Same.xaml/Default.json";
    const auto rightAuthored = root / "ui/SampleData/ui/right/Same.xaml/Default.json";
    const auto otherPreset = authored.parent_path() / "Empty.json";
    const std::string xaml = R"(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"><TextBlock Text="{Binding Profile.Name, FallbackValue=No title}"/></Grid>)";
    const std::string seed = "{\n \"Profile\": { \"Name\": \"Seed title\", \"Enabled\": true },\n \"Rows\": [{\"Name\":\"Prior item\"}],\n \"Exact\": 9007199254740993, \"Unrelated\": \"unchanged\"\n}\n";
    CHECK_TRUE(WriteFileUtf8(a, xaml) && WriteFileUtf8(b, xaml) && WriteFileUtf8(shared, seed));
    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.dpiScale = 2.0f;
    cfg.autoSpawnEngineDaemon = false;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    StudioWorkbenchSession session(cfg);
    std::string error;
    CHECK_TRUE(session.InitializeUI(&error) && session.OpenProject(root, &error));
    auto& host = session.AppHost();
    const auto shell = host.RootScriptObject();
    host.InjectResize(1160, 820); // logical workbench size; the pointer still runs at 200% DPI
    const auto settle = [&] { session.StepFrame(1.0f / 60); session.StepFrame(1.0f / 60); };
    const auto openAsset = [&](std::string path) {
        EditorCommandPayload p{};
        p.assetPath = std::move(path);
        if (!session.ExecuteCommand("open_asset", p)) return false;
        settle();
        return true;
    };
    const auto openPanel = [&] {
        if (!host.InvokeScriptMethod(shell, "OpenXamlDataPanel", {})) return false;
        settle();
        return true;
    };
    const auto revision = [&] {
        aero::UnifiedValue v{};
        if (host.ReadScriptMember(shell, "_xamlDataPanelRevision", v)) {
            if (const auto* n = std::get_if<std::int64_t>(&v)) return *n;
        }
        return std::int64_t{-1};
    };
    const auto panelScope = [&] {
        aero::UnifiedValue v{};
        if (host.ReadScriptMember(shell, "_xamlDataPanelScope", v)) {
            if (const auto* s = std::get_if<aero::StringValue>(&v)) return s->str();
        }
        return std::string{};
    };
    const auto ui = [&](std::string_view op, int row = 0, std::string_view field = {},
                        std::string_view kind = {}, std::string_view val = {}, bool on = false) {
        const auto text = [](std::string_view s) { return aero::UnifiedValue{aero::StringValue{s}}; };
        if (!host.InvokeScriptMethod(shell, "SubmitXamlDataPanel",
            {text(op), aero::UnifiedValue{static_cast<std::int64_t>(row)}, text(field), text(kind), text(val), aero::UnifiedValue{on}})) return false;
        settle();
        return true;
    };
    const auto containsText = [&](std::string_view expected) {
        aero::UnifiedValue v{}, n{};
        aero::NativeHandle handle{};
        if (!host.ReadScriptMember(shell, "XamlLiveCanvasHost", v)) return false;
        const auto* board = std::get_if<aero::ObjectRef>(&v);
        if (!board || !host.ReadScriptMember(*board, "__nativeHandle", n) || !n.tryGetNativeHandle(handle)) return false;
        std::vector<aero::VisualNodeId> stack{host.World().ResolveHandle(handle)};
        while (!stack.empty()) {
            const auto id = stack.back();
            stack.pop_back();
            const auto* node = host.World().GetNode(id);
            if (!node) continue;
            if (node->HasTextData() && node->Text().text == expected) return true;
            stack.insert(stack.end(), node->children.begin(), node->children.end());
        }
        return false;
    };
    CHECK_TRUE(openAsset("ui/left/Same.xaml"));
    const auto sourceA = session.XamlController().SourceText();
    const auto diskA = ReadFileUtf8(a);
    const auto diskB = ReadFileUtf8(b);
    CHECK_TRUE(openPanel());
    const auto scopeA = panelScope();
    const auto firstRev = revision();
    CHECK_TRUE(!scopeA.empty() && firstRev > 0 && !std::filesystem::exists(authored));
    CHECK_TRUE(containsText("Seed title"));

    // Records work through actual 200%-DPI pointer and keyboard events, not
    // through the editor command fixture used by the rest of this test.
    const float dp = host.WindowHost().DpiScale();
    const auto named = [&](std::string_view n) {
        return host.FindVisualByOwnerName(n);
    };
    const auto rect = [&](aero::VisualNodeId id) {
        using Q = aero::VisualLayoutRectQuery;
        return aero::Rect{host.World().GetLayoutRectScalar(id, Q::ViewportX),
            host.World().GetLayoutRectScalar(id, Q::ViewportY),
            host.World().GetLayoutRectScalar(id, Q::ViewportWidth),
            host.World().GetLayoutRectScalar(id, Q::ViewportHeight)};
    };
    const auto pulse = [&](aero::KeyCode key, std::uint8_t mods = 0) {
        host.InjectKey(key, true, mods);
        host.InjectKey(key, false, mods);
        settle();
    };
    const auto lamp = [&](std::string_view n, bool dbl = false) {
        auto id = named(n);
        if (!id.IsValid()) return false;
        auto r = rect(id);
        if (r.width <= 1 || r.height <= 1) return false;
        host.InjectPointerMove((r.x + r.width * 0.5f) * dp, (r.y + r.height * 0.5f) * dp);
        settle();
        r = rect(id);
        if (r.width <= 1 || r.height <= 1) return false;
        const auto x = (r.x + r.width * 0.5f) * dp;
        const auto y = (r.y + r.height * 0.5f) * dp;
        host.InjectClick(x, y);
        if (dbl) host.InjectClick(x, y);
        settle();
        return true;
    };
    const auto alive = [&](std::string_view n) {
        const auto id = named(n);
        if (!id.IsValid()) return false;
        const auto r = rect(id);
        return r.width > 1.f && r.height > 1.f;
    };
    const auto data = [&]() -> std::string {
        aero::UnifiedValue value{};
        if (!host.ReadScriptMember(shell, "_xamlDataPanelRawText", value)) return {};
        const auto* raw = std::get_if<aero::StringValue>(&value);
        return raw ? raw->str() : std::string{};
    };
    const auto pointerIn = [&](const aero::Rect& r) {
        host.InjectPointerMove((r.x + r.width * .5f)*dp, (r.y + r.height * .5f)*dp);
        settle();
    };
    const auto pointerAway = [&] {
        host.InjectPointerMove(1600, 1250);
        for (int i = 0; i < 20; ++i) session.StepFrame(1.f / 60);
    };
    const auto sameRect = [](const aero::Rect& a, const aero::Rect& b) {
        return std::abs(a.x-b.x) < .1f && std::abs(a.y-b.y) < .1f &&
            std::abs(a.width-b.width) < .1f && std::abs(a.height-b.height) < .1f;
    };
    CHECK_TRUE(std::abs(dp - 2.f) < 0.01f);
    CHECK_TRUE(!named("XamlDataSetField").IsValid() && !named("XamlDataOpenRecordFields").IsValid());
    CHECK_TRUE(lamp("XamlDataValue_7", true) && alive("XamlDataInlineValue") && !alive("XamlDataRowActions"));
    host.InjectTextInput("1e+");
    pulse(aero::KeyCode::Enter);
    pointerIn(rect(named("XamlDataValue_8")));
    CHECK_TRUE(revision() == firstRev && data() == seed &&
               alive("XamlDataInlineValue") && alive("XamlDataInlineIssue_7") && !alive("XamlDataRowActions"));
    pulse(aero::KeyCode::Escape);
    CHECK_TRUE(!alive("XamlDataInlineValue") && !alive("XamlDataInlineIssue_7") && data() == seed);
    pointerIn(rect(named("XamlDataValue_7")));
    CHECK_TRUE(alive("XamlDataRowActions"));
    CHECK_TRUE(lamp("XamlDataRow_1"));
    pointerAway();
    CHECK_TRUE(!alive("XamlDataRowActions"));
    const auto initialValue = rect(named("XamlDataValue_2"));
    const auto initialFieldGrip = rect(named("XamlDataGrip_2"));
    pointerIn(initialValue);
    const auto fieldRail = rect(named("XamlDataRowActions"));
    CHECK_TRUE(alive("XamlDataRowActions") &&
        sameRect(initialValue, rect(named("XamlDataValue_2"))) &&
        sameRect(initialFieldGrip, rect(named("XamlDataGrip_2"))) &&
        (fieldRail.y >= initialValue.y + initialValue.height || fieldRail.y + fieldRail.height <= initialValue.y));
    CHECK_TRUE(lamp("XamlDataValue_2", true) && alive("XamlDataInlineValue") &&
        !alive("XamlDataRowActions"));
    host.InjectTextInput("Inline edit");
    pulse(aero::KeyCode::Enter);
    CHECK_TRUE(!alive("XamlDataInlineValue") && data().find("Inline edit") != std::string::npos);
    pointerIn(rect(named("XamlDataValue_2")));
    CHECK_TRUE(alive("XamlDataRowActions"));
    CHECK_TRUE(ui("undo") && data() == seed);
    CHECK_TRUE(lamp("XamlDataValue_2", true) && alive("XamlDataInlineValue"));
    host.InjectTextInput("Never committed");
    CHECK_TRUE(lamp("XamlDataJsonTab"));
    CHECK_TRUE(!alive("XamlDataInlineValue") && data() == seed);
    CHECK_TRUE(lamp("XamlDataRecordsTab") && lamp("XamlDataParent"));
    CHECK_TRUE(lamp("XamlDataRow_4"));
    pointerAway();
    CHECK_TRUE(!alive("XamlDataRowActions"));
    const auto grip = rect(named("XamlDataGrip_5"));
    const auto header = rect(named("XamlDataRow_5"));
    const auto rowRect = rect(named("XamlDataRowGeometry_5"));
    const auto scrolling = rect(named("XamlDataRecordList"));
    pointerIn(header);
    const auto rail = rect(named("XamlDataRowActions"));
    CHECK_TRUE(grip.width > 1.f && header.width > 1.f && rail.width > 1.f &&
        sameRect(grip, rect(named("XamlDataGrip_5"))) && sameRect(header, rect(named("XamlDataRow_5"))) &&
        sameRect(rowRect, rect(named("XamlDataRowGeometry_5"))) && sameRect(scrolling, rect(named("XamlDataRecordList"))) &&
        header.x + header.width >= rowRect.x + rowRect.width - 1.f &&
        rail.x > grip.x + grip.width && rail.x >= scrolling.x && rail.x + rail.width <= scrolling.x + scrolling.width &&
        rail.y >= scrolling.y && rail.y + rail.height <= scrolling.y + scrolling.height &&
        std::abs((rail.x + rail.width) - (rowRect.x + rowRect.width - 2.f)) < 2.f &&
        std::abs(rail.y - (header.y + header.height*.5f)) < 2.f);
    // Travel within the row's upper half before crossing into the rail.
    host.InjectPointerMove((rail.x+rail.width*.5f)*dp, (rail.y-2.f)*dp);
    settle();
    CHECK_TRUE(alive("XamlDataRowActions") && lamp("XamlDataDuplicateRow"));
    const auto copied = data();
    const auto first = copied.find("Prior item");
    CHECK_TRUE(first != std::string::npos && copied.find("Prior item", first + 1) != std::string::npos);
    CHECK_TRUE(lamp("XamlDataRow_5"));
    pulse(aero::KeyCode::F10, aero::KeyMod_Shift);
    CHECK_TRUE(alive("XamlDataRowActions"));
    pulse(aero::KeyCode::Escape);
    CHECK_TRUE(!alive("XamlDataRowActions") && data()==copied);
    pulse(aero::KeyCode::F10, aero::KeyMod_Shift);
    // First icon is Copy, left wraps to Delete. Dispatch using keyboard from the overlay.
    CHECK_TRUE(alive("XamlDataRowActions"));
    pulse(aero::KeyCode::Left);
    pulse(aero::KeyCode::Space);
    const auto remaining = data().find("Prior item");
    CHECK_TRUE(remaining != std::string::npos && data().find("Prior item", remaining+1) == std::string::npos);
    CHECK_TRUE(ui("undo") && data() == copied && ui("undo") && data() == seed);
    CHECK_TRUE(lamp("XamlDataRow_5", true) && alive("XamlDataValue_6"));
    CHECK_TRUE(lamp("XamlDataParent") && lamp("XamlDataParent"));
    CHECK_TRUE(!std::filesystem::exists(authored) && ReadFileUtf8(shared) == seed);

    // A scrollable Records array uses the same viewport bounds. Re-anchor
    // across resize/wheel, and never leave a tool on an off-screen record.
    std::string scrolledSeed = R"({"Rows":[)";
    for (int i = 0; i < 48; ++i) {
        if (i > 0) scrolledSeed += ",";
        scrolledSeed += "{\"Name\":\"Entry " + std::to_string(i) + "\"}";
    }
    scrolledSeed += "]}";
    CHECK_TRUE(ui("raw", 0, {}, {}, scrolledSeed));
    CHECK_TRUE(lamp("XamlDataRow_1") && lamp("XamlDataRow_2"));
    const auto sv = rect(named("XamlDataRecordList"));
    CHECK_TRUE(alive("XamlDataRowActions") && sv.height > 80.f && sv.height < 750.f && sv.width < 325.f);
    const auto revealRecord = [&](std::int64_t row) {
        return host.InvokeScriptMethod(shell, "FocusXamlDataContainer",
            {aero::UnifiedValue{std::int64_t{1}}, aero::UnifiedValue{row}});
    };
    CHECK_TRUE(revealRecord(96));
    pointerAway();
    const auto lastRow = rect(named("XamlDataRow_96"));
    const auto lastRail = rect(named("XamlDataRowActions"));
    std::cout << "[DATA OVERLAY] viewport " << sv.x << ',' << sv.y << ' ' << sv.width << 'x' << sv.height
        << " first y=" << rect(named("XamlDataRow_2")).y << " last y/h=" << lastRow.y << '/' << lastRow.height
        << " rail y/h=" << lastRail.y << '/' << lastRail.height << '\n';
    CHECK_TRUE(lastRow.y > sv.y && rect(named("XamlDataRow_2")).y < sv.y &&
        alive("XamlDataRowActions") && lastRail.y >= sv.y && lastRail.y + lastRail.height <= sv.y + sv.height &&
        std::abs(lastRail.y + lastRail.height - (lastRow.y + lastRow.height*.5f)) < 2.f);
    CHECK_TRUE(revealRecord(2));
    pointerAway();
    CHECK_TRUE(alive("XamlDataRowActions"));
    const auto restoredRail = rect(named("XamlDataRowActions"));
    CHECK_TRUE(restoredRail.x >= sv.x && restoredRail.x + restoredRail.width <= sv.x + sv.width &&
        std::abs(restoredRail.y - (rect(named("XamlDataRow_2")).y + 11.f)) < 2.f);
    CHECK_TRUE(lamp("XamlDataParent") && ui("undo") && data()==seed && !std::filesystem::exists(authored));

    // Stage a nested String, Number and List change using the real panel command.
    CHECK_TRUE(ui("edit", 2, {}, {}, "Draft title") && revision() > firstRev);
    CHECK_TRUE(ui("add", 1, "Rank", "Number", "12.7500"));
    const auto edited = revision();
    CHECK_TRUE(ui("add", 1, "Name", "Boolean", "true") && revision() == edited); // duplicate key
    CHECK_TRUE(ui("add", 1, "Bad", "Number", "1e+") && revision() == edited);
    CHECK_TRUE(ui("add", 2, "Not an object", "String", "prohibited") && revision() == edited);
    CHECK_TRUE(ui("add", 5, {}, "Object"));
    CHECK_TRUE(ui("add", 8, "Enabled", "Boolean", "false"));
    CHECK_TRUE(ui("delete", 3));
    CHECK_TRUE(!std::filesystem::exists(authored) && ReadFileUtf8(shared) == seed &&
               containsText("Seed title") && !containsText("Draft title"));

    CHECK_TRUE(ui("preview", 0, {}, {}, {}, true) && containsText("Draft title"));
    CHECK_TRUE(!std::filesystem::exists(authored) && session.XamlController().SourceText() == sourceA);
    CHECK_TRUE(ui("preview", 0, {}, {}, {}, false) && containsText("Seed title"));
    CHECK_TRUE(ui("preview", 0, {}, {}, {}, true) && containsText("Draft title"));

    EditorCommandPayload wrong{};
    wrong.extras["operation"] = "edit";
    wrong.extras["sampleScope"] = scopeA;
    wrong.extras["revision"] = std::to_string(firstRev);
    wrong.extras["node"] = "2";
    wrong.textPayload = "Stale write";
    CHECK_TRUE(!session.ExecuteCommand("xaml_data_panel", wrong) && containsText("Draft title"));

    EditorCommandPayload globalSample{};
    globalSample.extras["enabled"] = "0";
    CHECK_TRUE(session.ExecuteCommand("xaml_toggle_sample_data", globalSample));
    settle();
    CHECK_TRUE(containsText("Draft title")); // independent from the legacy quick-sample switch
    CHECK_TRUE(openAsset("ui/right/Same.xaml") && !containsText("Seed title") && !containsText("Draft title"));
    CHECK_TRUE(!session.ExecuteCommand("xaml_data_panel", wrong) && !std::filesystem::exists(rightAuthored));
    globalSample.extras["enabled"] = "1";
    CHECK_TRUE(session.ExecuteCommand("xaml_toggle_sample_data", globalSample));
    settle();
    CHECK_TRUE(containsText("Seed title"));
    CHECK_TRUE(openAsset("ui/left/Same.xaml") && containsText("Draft title") && openPanel());
    CHECK_TRUE(ui("save") && containsText("Draft title") && std::filesystem::is_regular_file(authored));
    const auto saved = ReadFileUtf8(authored);
    CHECK_TRUE(saved.find("\"Exact\": 9007199254740993, \"Unrelated\": \"unchanged\"") != std::string::npos);
    CHECK_TRUE(saved.find("\"Rank\": 12.7500") != std::string::npos && saved.find("\"Enabled\": false") != std::string::npos);
    CHECK_TRUE(saved.find("\"Enabled\": true") == std::string::npos && ReadFileUtf8(shared) == seed);
    CHECK_TRUE(session.XamlController().SourceText() == sourceA && ReadFileUtf8(a) == diskA && ReadFileUtf8(b) == diskB);

    CHECK_TRUE(ui("edit", 2, {}, {}, "Do not overwrite"));
    const auto external = "{ \"Profile\": { \"Name\": \"External title\" } }\n";
    CHECK_TRUE(WriteFileUtf8(authored, external));
    auto guarded = wrong;
    guarded.extras["operation"] = "save";
    guarded.extras["revision"] = std::to_string(revision());
    CHECK_TRUE(!session.ExecuteCommand("xaml_data_panel", guarded) && ReadFileUtf8(authored) == external);
    CHECK_TRUE(ui("reload"));
    const std::string malformed = "{ \"Profile\": [";
    CHECK_TRUE(WriteFileUtf8(authored, malformed) && ui("reload"));
    guarded.extras["revision"] = std::to_string(revision());
    CHECK_TRUE(!session.ExecuteCommand("xaml_data_panel", guarded) && ReadFileUtf8(authored) == malformed);

    EditorCommandPayload preset{};
    preset.textPayload = "Empty";
    CHECK_TRUE(session.ExecuteCommand("set_design_data_preset", preset) && openPanel());
    CHECK_TRUE(panelScope() != scopeA && !session.ExecuteCommand("xaml_data_panel", guarded));
    CHECK_TRUE(!std::filesystem::exists(otherPreset) && ReadFileUtf8(authored) == malformed &&
               ReadFileUtf8(shared) == seed && ReadFileUtf8(a) == diskA);

    // Do not grant or alter machine symlink privileges just for this test.
    const ScopedTempDir other("outside_dataset_seed");
    const auto outside = other.path / "seed.json";
    const std::string outsideBytes = R"({"Profile":{"Name":"Outside project"}})";
    CHECK_TRUE(WriteFileUtf8(outside, outsideBytes));
    preset.textPayload = "OutsideCheck";
    CHECK_TRUE(session.ExecuteCommand("set_design_data_preset", preset));
    globalSample.extras["enabled"] = "0";
    CHECK_TRUE(session.ExecuteCommand("xaml_toggle_sample_data", globalSample));
    std::error_code links;
    std::filesystem::create_symlink(outside, root / "sampledata/OutsideCheck.json", links);
    if (!links) {
        CHECK_TRUE(openPanel());
        guarded.extras["sampleScope"] = panelScope();
        guarded.extras["revision"] = std::to_string(revision());
        CHECK_TRUE(!session.ExecuteCommand("xaml_data_panel", guarded));
        CHECK_TRUE(!std::filesystem::exists(authored.parent_path() / "OutsideCheck.json") &&
                   !containsText("Outside project") && ReadFileUtf8(outside) == outsideBytes);
        std::filesystem::create_symlink(shared, root / "sampledata/InsideCheck.json", links);
        CHECK_TRUE(!links);
        preset.textPayload = "InsideCheck";
        CHECK_TRUE(session.ExecuteCommand("set_design_data_preset", preset) && openPanel());
        CHECK_TRUE(ui("preview", 0, {}, {}, {}, true) && containsText("Seed title"));
    } else {
        std::cout << "[SKIP] Optional dataset link check: " << links.message() << '\n';
    }
    // Stage 3: verify Data Panel draft Undo, +Bind Control insertion, and TextBlock +Rich Run.
    preset.textPayload = "Default";
    CHECK_TRUE(session.ExecuteCommand("set_design_data_preset", preset) && openAsset("ui/right/Same.xaml") && openPanel());
    CHECK_TRUE(ui("edit", 2, {}, {}, "Temp Title") && ui("preview", 0, {}, {}, {}, true) && containsText("Temp Title"));
    CHECK_TRUE(ui("undo") && containsText("Seed title"));
    const auto bindingToken = [&] {
        aero::UnifiedValue v{};
        if (host.ReadScriptMember(shell, "_xamlDataPanelTargetToken", v)) {
            if (const auto* s = std::get_if<aero::StringValue>(&v)) return s->str();
        }
        return std::string{};
    };
    const auto submit = [&](const char* op) {
        EditorCommandPayload data{};
        data.extras["operation"] = op;
        data.extras["sampleScope"] = panelScope();
        data.extras["revision"] = std::to_string(revision());
        return data;
    };
    auto bindDraft = submit("raw");
    bindDraft.textPayload = R"JSON({
      "Profile":{"Name":"Seed title"},"Score":99,"Other":39,"Rows":[{"Tip":"Template only"}]
    })JSON";
    CHECK_TRUE(session.ExecuteCommand("xaml_data_panel", bindDraft));
    settle();
    const auto identity = [&](EditorCommandPayload& request, int row, const char* pointer,
                              const char* intent, int target) {
        request.extras["sampleScope"] = panelScope();
        request.extras["revision"] = std::to_string(revision());
        request.extras["rowPointer"] = pointer;
        request.extras["bindIntent"] = intent;
        request.extras["targetToken"] = bindingToken();
        request.SetExtraInt("node", row);
        request.SetExtraInt("elementId", target);
    };
    const auto docRoot = session.XamlController().Dom().RootElementId();
    session.XamlController().SelectElement(docRoot);
    auto insertName = submit("bind_control");
    insertName.propPath = "Profile.Name";
    insertName.extras["kind"] = "String";
    identity(insertName, 2, "/Profile/Name", "insert", docRoot);
    CHECK_TRUE(!bindingToken().empty() && session.ExecuteCommand("xaml_data_panel", insertName));
    CHECK_TRUE(session.XamlController().SourceText().find("Text=\"{Binding Profile.Name}\"") != std::string::npos);
    int tbId = -1;
    for (const auto& el : session.XamlController().Dom().Elements()) {
        if (el.localName == "TextBlock") { tbId = el.id; break; }
    }
    CHECK_TRUE(tbId >= 0);
    EditorCommandPayload richReq{};
    richReq.SetExtraInt("elementId", tbId);
    richReq.textPayload = "Highlight";
    CHECK_TRUE(session.ExecuteCommand("xaml_insert_rich_run", richReq));
    CHECK_TRUE(session.XamlController().SourceText().find("<Run Text=\"Highlight\"") != std::string::npos);

    // Stage 4: verify Design Data 1-click / drag-to-bind (bind_selected) + autoPreview + Undo.
    {
        EditorCommandPayload insPlain{};
        insPlain.textPayload = "TextBlock";
        session.XamlController().SelectElement(session.XamlController().Dom().RootElementId());
        CHECK_TRUE(session.ExecuteCommand("xaml_insert_control", insPlain));
        int bindTargetId = -1;
        for (const auto& el : session.XamlController().Dom().Elements()) {
            if (el.localName == "TextBlock" && el.id != tbId) { bindTargetId = el.id; }
        }
        CHECK_TRUE(bindTargetId >= 0);
        const std::string beforeBind = session.XamlController().SourceText();

        EditorCommandPayload bindSel{};
        bindSel.propPath = "Profile.Name";
        bindSel.extras["operation"] = "bind_selected";
        bindSel.extras["kind"] = "String";
        bindSel.extras["autoPreview"] = "1";
        identity(bindSel, 2, "/Profile/Name", "existing", bindTargetId);
        auto staleDrag = bindSel;
        staleDrag.extras["revision"] = std::to_string(revision() - 1);
        auto wrongRow = bindSel;
        wrongRow.extras["rowPointer"] = "/Other";
        auto rootCannotUseTemplateField = bindSel;
        rootCannotUseTemplateField.propPath = "Tip";
        identity(rootCannotUseTemplateField, 7, "/Rows/0/Tip", "existing", bindTargetId);
        auto wrongTarget = bindSel;
        wrongTarget.extras["targetToken"] = "expired target";
        CHECK_TRUE(!session.ExecuteCommand("xaml_data_panel", staleDrag) &&
                   !session.ExecuteCommand("xaml_data_panel", wrongRow) &&
                   !session.ExecuteCommand("xaml_data_panel", rootCannotUseTemplateField) &&
                   !session.ExecuteCommand("xaml_data_panel", wrongTarget) &&
                   session.XamlController().SourceText() == beforeBind);
        CHECK_TRUE(session.ExecuteCommand("xaml_data_panel", bindSel));
        settle();
        CHECK_TRUE(session.XamlController().Dom().GetAttributeValue(bindTargetId, "Text").value_or("") == "{Binding Profile.Name}");
        CHECK_TRUE(session.ExecuteCommand("undo") && session.XamlController().SourceText() == beforeBind);

        // A spatial Number drop creates the typed control plus binding in one source patch.
        EditorCommandPayload drop = bindSel;
        drop.extras["operation"] = "bind_control";
        drop.propPath = "Score";
        drop.extras["kind"] = "Number";
        drop.extras["useDropPos"] = "1";
        identity(drop, 3, "/Score", "insert", session.XamlController().Dom().RootElementId());
        drop.xamlClickX = 38.0f;
        drop.xamlClickY = 26.0f;
        const std::string beforeTypedDrop = session.XamlController().SourceText();
        CHECK_TRUE(session.ExecuteCommand("xaml_data_panel", drop));
        int progressId = -1;
        for (const auto& el : session.XamlController().Dom().Elements()) {
            if (el.localName == "ProgressBar") progressId = el.id;
        }
        CHECK_TRUE(progressId >= 0 &&
            session.XamlController().Dom().GetAttributeValue(progressId, "Value").value_or("") == "{Binding Score}");
        EditorCommandPayload replace = drop;
        replace.extras["operation"] = "bind_selected";
        replace.extras["useDropPos"] = "0";
        replace.propPath = "Other";
        identity(replace, 4, "/Other", "existing", progressId);
        const std::string beforeRejectedReplace = session.XamlController().SourceText();
        CHECK_TRUE(!session.ExecuteCommand("xaml_data_panel", replace) &&
            session.XamlController().SourceText() == beforeRejectedReplace);
        CHECK_TRUE(session.ExecuteCommand("undo") && session.XamlController().SourceText() == beforeTypedDrop);

        // Verify add with autoPreview="1" adds field and turns preview live automatically.
        EditorCommandPayload addLive{};
        addLive.propPath = "ScoreNew";
        addLive.textPayload = "99";
        addLive.extras["operation"] = "add";
        addLive.extras["sampleScope"] = panelScope();
        addLive.extras["revision"] = std::to_string(revision());
        addLive.extras["node"] = "0";
        addLive.extras["kind"] = "Number";
        addLive.extras["autoPreview"] = "1";
        CHECK_TRUE(session.ExecuteCommand("xaml_data_panel", addLive));
        settle();
        aero::UnifiedValue prevVal{};
        bool prevOn = false;
        CHECK_TRUE(host.ReadScriptMember(shell, "_xamlDataPanelPreview", prevVal) && prevVal.tryGetBool(prevOn) && prevOn);
    }
    // The Records and JSON surfaces share a single revisioned native text
    // draft. Prove exact bytes and last valid preview, not just an API reply.
    {
        auto command = [&](const char* op, int node, std::string text = {}, int destination = -1) {
            EditorCommandPayload request{};
            request.extras["operation"] = op;
            request.extras["sampleScope"] = panelScope();
            request.extras["revision"] = std::to_string(revision());
            if (node >= 0) request.SetExtraInt("node", node);
            if (destination >= 0) request.SetExtraInt("toIndex", destination);
            request.textPayload = std::move(text);
            const bool ok = session.ExecuteCommand("xaml_data_panel", request);
            settle();
            return ok;
        };
        const auto stringMember = [&](const char* member) {
            aero::UnifiedValue v{};
            if (host.ReadScriptMember(shell, member, v)) {
                if (const auto* s = std::get_if<aero::StringValue>(&v)) return s->str();
            }
            return std::string{};
        };
        const auto validJsonDraft = [&] {
            aero::UnifiedValue v{};
            bool valid = false;
            return host.ReadScriptMember(shell, "_xamlDataPanelRawValid", v) && v.tryGetBool(valid) && valid;
        };
        const auto draftText = [&] { return stringMember("_xamlDataPanelRawText"); };
        const std::string good = R"JSON({
  "Profile": {"Name":"Raw preview stays visible"},
  "Rows": [
    {"Name":"First","Rank":12.7500},
    {"Name":"Second","Exact":9007199254740993}
  ]
}
)JSON";
        const std::string bad = R"JSON({
  "Profile": {"Name":"Invalid must not reach the stage"},
  "Rows": [{"Name":"First",}]
}
)JSON";
        CHECK_TRUE(command("raw", -1, good));
        CHECK_TRUE(validJsonDraft() && draftText() == good);
        CHECK_TRUE(ui("preview", 0, {}, {}, {}, true) && containsText("Raw preview stays visible"));
        const auto beforeBadRevision = revision();
        (void)command("raw", -1, bad);
        CHECK_TRUE(revision() > beforeBadRevision && !validJsonDraft() && draftText() == bad &&
                   containsText("Raw preview stays visible") &&
                   !containsText("Invalid must not reach the stage"));
        CHECK_TRUE(!command("save", -1) && !std::filesystem::exists(rightAuthored));
        CHECK_TRUE(!command("move", 4, {}, 1) && draftText() == bad);
        CHECK_TRUE(command("undo", -1) && validJsonDraft() && draftText() == good &&
                   containsText("Raw preview stays visible"));

        // Preorder index: root, Profile, Name, Rows, first object (4).
        CHECK_TRUE(command("move", 4, {}, 1));
        const auto moved = draftText();
        CHECK_TRUE(validJsonDraft() && moved.find("Second") < moved.find("First") &&
                   moved.find("12.7500") != std::string::npos &&
                   moved.find("9007199254740993") != std::string::npos);
        CHECK_TRUE(command("duplicate", 4));
        const auto doubled = draftText();
        CHECK_TRUE(doubled.find("Second") != doubled.rfind("Second"));
        CHECK_TRUE(command("undo", -1) && draftText() == moved);
        CHECK_TRUE(command("undo", -1) && draftText() == good);
        CHECK_TRUE(command("save", -1) && ReadFileUtf8(rightAuthored) == good &&
                   containsText("Raw preview stays visible"));
        CHECK_TRUE(ReadFileUtf8(shared) == seed && ReadFileUtf8(a) == diskA &&
                   ReadFileUtf8(b) == diskB);
    }
    return 0;
}
