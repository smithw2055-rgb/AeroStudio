int TestMotionAdvancedImport() {
    using namespace aero_studio;
    using namespace aero::motion;
    const ScopedTempDir project("motion_advanced_import");
    WorkbenchConfig cfg{};
    cfg.studioRootDir=AEROSTUDIO_ROOT_DIR; cfg.stdlibDllPath=AEROGUI_STDLIB_DLL_PATH;
    cfg.headless=true; cfg.autoSpawnEngineDaemon=false; cfg.preferSoftwareRasterizer=true;
    cfg.uiBackend=aero::RequestedBackend::Software; cfg.preferencesPathOverride=project.path/"prefs";
    StudioWorkbenchSession session(cfg);
    std::string error;
    CHECK_TRUE(session.InitializeUI(&error));
    CHECK_TRUE(session.OpenProject(project.path,&error));
    auto source=project.path/"Symbols.svg";
    CHECK_TRUE(aero_studio::detail::WriteFileUtf8(source,R"svg(
<svg xmlns="http://www.w3.org/2000/svg" width="120" height="80">
 <style>rect{fill:#00ff00}.mark{fill:#0000ff;stroke:currentColor}#a{fill:#ff0000} #a:hover{opacity:0}</style>
 <defs>
   <symbol id="badge" viewBox="0 0 10 20"><path id="ink" d="M1 1H9V19H1Z"/></symbol>
   <g id="cycle"><use href="#cycle"/></g>
   <clipPath id="window"><rect x="2" y="58" width="18" height="15"/></clipPath>
   <mask id="alpha"><rect width="30" height="30" fill="white" opacity="0.4"/></mask>
 </defs>
 <use id="first" href="#badge" x="10" y="2" width="20" height="40" fill="#123456"/>
 <use id="second" href="#badge" x="70" y="2" width="20" height="40" fill="#abcdef"/>
 <use href="#cycle"/>
 <use href="https://example.invalid/asset.svg#badge"/>
 <g color="#303030" clip-path="url(#window)">
   <rect id="a" class="mark" x="2" y="55" width="20" height="20" fill="black"/>
   <rect id="b" class="mark" x="20" y="55" width="10" height="10" style="fill:#221100"/>
 </g>
 <rect id="veil" x="60" y="58" width="20" height="20" mask="url(#alpha)"/>
 <text id="EditableLabel" x="90" y="72" fill="#221133" style="font-family:Arial;font-size:14px;font-weight:bold;text-anchor:middle">Editable &amp; text</text>
 <text><textPath href="#missing">Text on missing path</textPath></text>
</svg>)svg"));
    EditorCommandPayload payload{};
    payload.assetPath=source.string();
    payload.SetExtraString("targetFolder","Motion");
    payload.SetExtraBool("openAfterImport",false);
    CHECK_TRUE(session.ExecuteCommand("motion_import_rive",payload));
    MotionDocumentOwner imported;
    CHECK_TRUE(DecodeAmobFromFile(project.path/"Motion/Symbols.amob",imported,&error));
    const auto& v=imported.View();
    CHECK_TRUE(v.artboards.size()==1u && v.artboards[0].renderOrderRange.count==6u);
    auto find=[&](std::string_view name)->const MotionNodeDef* {
        for(const auto& n:v.nodes)if(v.ResolveString(n.name)==name)return &n;
        return nullptr;
    };
    const auto *first=find("first / ink"),*second=find("second / ink"),*a=find("a"),*b=find("b");
    CHECK_TRUE(first && second && a && b);
    CHECK_TRUE(first->clipsRange.count==1u && second->clipsRange.count==1u &&
        v.clipRefs[first->clipsRange.offset].sourceNodeIdx!=v.clipRefs[second->clipsRange.offset].sourceNodeIdx);
    CHECK_TRUE(v.pathVertices[v.paths[first->pathsRange.offset].verticesRange.offset].x==12.0f);
    CHECK_TRUE(v.pathVertices[v.paths[second->pathsRange.offset].verticesRange.offset].x==72.0f);
    CHECK_TRUE(v.paints[first->paintsRange.offset].solidArgb==0xff123456u &&
        v.paints[second->paintsRange.offset].solidArgb==0xffabcdefu);
    CHECK_TRUE(a->clipsRange.count==1u && b->clipsRange.count==1u &&
        v.clipRefs[a->clipsRange.offset].sourceNodeIdx==v.clipRefs[b->clipsRange.offset].sourceNodeIdx);
    CHECK_TRUE(a->paintsRange.count==2u && v.paints[a->paintsRange.offset].solidArgb==0xffff0000u &&
        v.paints[a->paintsRange.offset+1u].solidArgb==0xff303030u && v.paints[b->paintsRange.offset].solidArgb==0xff221100u);
    CHECK_TRUE(v.texts.size()==1u);
    const auto& label=v.texts[0];
    CHECK_TRUE(v.ResolveString(label.text)=="Editable & text" && v.ResolveString(label.fontFamily)=="Arial" &&
        label.fontSize==14.0f && label.fontWeight==700u && label.anchor==1u && label.argb==0xff221133u);
    CHECK_TRUE(v.nodes[label.ownerNodeIdx].x==90.0f && v.nodes[label.ownerNodeIdx].y==72.0f &&
        v.nodes[label.ownerNodeIdx].pathsRange.count==0u);
    auto reported=[&](std::string_view message){
        return std::any_of(session.ConsoleEntries().begin(),session.ConsoleEntries().end(),[&](const auto& entry){
            return entry.message.find(message)!=std::string::npos;
        });
    };
    CHECK_TRUE(reported("Cyclic") && reported("external") && reported("CSS selector") &&
        reported("mask") && reported("textPath"));

    EditorCommandPayload textEdit{};
    textEdit.assetPath="Motion/Symbols.amob";
    CHECK_TRUE(session.ExecuteCommand("motion_open",textEdit));
    auto& editor=session.MotionEditor();
    EditorCommandPayload selection{};
    selection.SetExtraInt("nodeIndex",label.ownerNodeIdx);
    CHECK_TRUE(session.ExecuteCommand("motion_select_node",selection));
    textEdit={};
    textEdit.propPath="MotionText/Content";
    textEdit.textPayload="Rank 1";
    CHECK_TRUE(session.ExecuteCommand("commit_prop",textEdit));
    MotionAuthoringController::TextView editView;
    CHECK_TRUE(editor.GetText(label.ownerNodeIdx,editView)&&editView.text=="Rank 1");
    CHECK_TRUE(session.ExecuteCommand("undo"));
    CHECK_TRUE(editor.GetText(label.ownerNodeIdx,editView)&&editView.text=="Editable & text");
    CHECK_TRUE(session.ExecuteCommand("redo"));
    CHECK_TRUE(editor.GetText(label.ownerNodeIdx,editView)&&editView.text=="Rank 1");
    CHECK_TRUE(session.ExecuteCommand("motion_add_text"));
    const auto addedIndex=editor.SelectedNodeIndex();
    CHECK_TRUE(addedIndex!=label.ownerNodeIdx && editor.GetText(addedIndex,editView) && editView.text=="Text");
    {
        EditorCommandPayload exportText{};
        exportText.assetPath="OutlinedLabel.json";
        CHECK_TRUE(session.ExecuteCommand("motion_export_lottie",exportText));
        std::ifstream exported(project.path/"OutlinedLabel.json",std::ios::binary);
        CHECK_TRUE(exported.good());
        const std::string lottie((std::istreambuf_iterator<char>(exported)),std::istreambuf_iterator<char>{});
        CHECK_TRUE(lottie.find("\"nm\":\"Outlined text\"")!=std::string::npos &&
                   lottie.find("\"ty\":5")==std::string::npos);
    }
    CHECK_TRUE(session.ExecuteCommand("motion_save"));
    MotionDocumentOwner edited;
    CHECK_TRUE(DecodeAmobFromFile(project.path/"Motion/Symbols.amob",edited,&error));
    CHECK_TRUE(edited.View().texts.size()==2u &&
        edited.View().ResolveString(edited.View().texts[0].text)=="Rank 1");

    CHECK_TRUE(editor.RemoveNode(addedIndex)&&!editor.GetText(addedIndex,editView));

    source=project.path/"PositionedText.svg";
    CHECK_TRUE(aero_studio::detail::WriteFileUtf8(source,R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="180" height="100">
<style>.marker{fill:#006633;font-style:italic;font-size:12px}</style>
<text id="Styled" x="30" y="40" font-family="Arial"><tspan id="Lead" class="marker" dx="2" dy="3">Lead</tspan><tspan id="Middle" x="65" y="45" font-weight="700" fill="#992222">Next<tspan id="End" x="98" dx="3" dy="2" font-family="Verdana">End</tspan></tspan></text>
<text id="Inline" x="2" y="18">A<tspan fill="blue" dx="3">B</tspan>C</text>
<text id="Centered" x="80" y="20" text-anchor="middle">A<tspan fill="blue">B</tspan>C</text>
<defs><path id="wave" d="M4 30 C30 0 65 70 105 40" transform="translate(10 11)"/></defs>
<text id="OnCurve" transform="translate(12 3)"><textPath href="#wave" startOffset="25%" side="right">Curved title</textPath></text>
</svg>)svg"));
    payload.assetPath=source.string();
    CHECK_TRUE(session.ExecuteCommand("motion_import_rive",payload));
    MotionDocumentOwner styled;
    CHECK_TRUE(DecodeAmobFromFile(project.path/"Motion/PositionedText.amob",styled,&error));
    const auto& svgText=styled.View();
    CHECK_TRUE(svgText.texts.size()==8u && svgText.artboards[0].renderOrderRange.count==8u);
    const auto& lead=svgText.texts[0];
    const auto& middle=svgText.texts[1];
    const auto& end=svgText.texts[2];
    CHECK_TRUE(svgText.ResolveString(lead.text)=="Lead" && lead.italic==1u && lead.fontSize==12.0f &&
        lead.argb==0xff006633u && svgText.nodes[lead.ownerNodeIdx].x==32.0f && svgText.nodes[lead.ownerNodeIdx].y==43.0f);
    CHECK_TRUE(svgText.ResolveString(middle.text)=="Next" && middle.fontWeight==700u && middle.argb==0xff992222u &&
        svgText.nodes[middle.ownerNodeIdx].x==65.0f && svgText.nodes[middle.ownerNodeIdx].y==45.0f);
    CHECK_TRUE(svgText.ResolveString(end.text)=="End" && svgText.ResolveString(end.fontFamily)=="Verdana" &&
        end.fontWeight==700u && svgText.nodes[end.ownerNodeIdx].x==101.0f && svgText.nodes[end.ownerNodeIdx].y==47.0f);
    CHECK_TRUE(svgText.ResolveString(svgText.texts[3].text)=="A");
    CHECK_TRUE(svgText.ResolveString(svgText.texts[4].text)=="B" && svgText.texts[4].argb==0xff0000ffu);
    CHECK_TRUE(svgText.ResolveString(svgText.texts[5].text)=="C");
    CHECK_TRUE(svgText.nodes[svgText.texts[4].ownerNodeIdx].x>5.0f &&
        svgText.nodes[svgText.texts[5].ownerNodeIdx].x>svgText.nodes[svgText.texts[4].ownerNodeIdx].x);
    CHECK_TRUE(svgText.ResolveString(svgText.texts[6].text)=="ABC");
    CHECK_TRUE(svgText.textPaths.size()==1u);
    const auto& textPath=svgText.textPaths[0];
    CHECK_TRUE(textPath.ownerNodeIdx==svgText.texts[7].ownerNodeIdx &&
        svgText.ResolveString(svgText.texts[7].text)=="Curved title" &&
        textPath.offsetIsPercent==1u && textPath.startOffset==0.25f && textPath.side==1u);
    const auto& guide=svgText.nodes[textPath.pathNodeIdx];
    CHECK_TRUE(guide.pathsRange.count==1u && guide.paintsRange.count==0u &&
        !svgText.paths[guide.pathsRange.offset].closed);
    const auto& start=svgText.pathVertices[svgText.paths[guide.pathsRange.offset].verticesRange.offset];
    CHECK_TRUE(start.x==26.0f && start.y==44.0f);
    EditorTransactionBus pathBus;
    MotionAuthoringController pathEditor(pathBus);
    CHECK_TRUE(pathEditor.LoadAmobFile(project.path/"Motion/PositionedText.amob",0u,0u,&error));
    MotionAuthoringController::TextView curveText;
    CHECK_TRUE(pathEditor.GetText(textPath.ownerNodeIdx,curveText));
    curveText.text="Edited curve";
    CHECK_TRUE(pathEditor.SetText(textPath.ownerNodeIdx,curveText));
    std::vector<std::uint8_t> savedTextPath;
    CHECK_TRUE(pathEditor.ExportAmobBytes(savedTextPath,&error));
    MotionDocumentOwner savedCurve;
    CHECK_TRUE(DecodeAmobOwned(savedTextPath.data(),savedTextPath.size(),savedCurve,&error));
    CHECK_TRUE(savedCurve.View().textPaths.size()==1u && savedCurve.View().textPaths[0].side==1u &&
        savedCurve.View().textPaths[0].startOffset==0.25f &&
        savedCurve.View().ResolveString(savedCurve.View().texts[7].text)=="Edited curve");
    CHECK_TRUE(reported("Unpositioned mixed-style SVG text"));

    EditorCommandPayload openCurveText{};
    openCurveText.assetPath="Motion/PositionedText.amob";
    CHECK_TRUE(session.ExecuteCommand("motion_open",openCurveText));
    EditorCommandPayload selectCurveText{};
    selectCurveText.SetExtraInt("nodeIndex",textPath.ownerNodeIdx);
    CHECK_TRUE(session.ExecuteCommand("motion_select_node",selectCurveText));
    EditorCommandPayload offsetEdit{};
    offsetEdit.propPath="MotionText/PathOffset";
    offsetEdit.floatVal=55.0f;
    offsetEdit.editPhase=2;
    CHECK_TRUE(session.ExecuteCommand("commit_prop",offsetEdit));
    MotionAuthoringController::TextView currentText;
    CHECK_TRUE(session.MotionEditor().GetText(textPath.ownerNodeIdx,currentText) &&
        currentText.pathAttached && currentText.pathOffsetIsPercent &&
        std::abs(currentText.pathStartOffset-0.55f)<1e-5f);
    CHECK_TRUE(session.ExecuteCommand("undo") &&
        session.MotionEditor().GetText(textPath.ownerNodeIdx,currentText) &&
        std::abs(currentText.pathStartOffset-0.25f)<1e-5f);
    const bool originalDirection=currentText.pathReversed;
    EditorCommandPayload reverseEdit{};
    reverseEdit.propPath="MotionText/PathReverse";
    reverseEdit.boolVal=!originalDirection;
    reverseEdit.SetExtraBool("hasBoolVal",true);
    CHECK_TRUE(session.ExecuteCommand("commit_prop",reverseEdit));
    CHECK_TRUE(session.MotionEditor().GetText(textPath.ownerNodeIdx,currentText) &&
        currentText.pathReversed!=originalDirection && std::abs(currentText.pathStartOffset-0.25f)<1e-5f);
    CHECK_TRUE(session.ExecuteCommand("undo") &&
        session.MotionEditor().GetText(textPath.ownerNodeIdx,currentText) && currentText.pathReversed==originalDirection);

#if defined(_WIN32)
    // Use an installed typeface under a unique alias in this session's live atlas.
    if (const char* windows=std::getenv("WINDIR")) {
        const auto arial=std::filesystem::path(windows)/"Fonts"/"arial.ttf";
        if (std::filesystem::is_regular_file(arial)) {
            const auto resources=session.AppHost().ResourceStore();
            CHECK_TRUE(resources && resources->Fonts().LoadTrueTypeFontFromFile(
                arial.generic_string(),"Studio Curve Export Arial",true));
            EditorCommandPayload fontEdit{};
            fontEdit.propPath="MotionText/FontFamily";
            fontEdit.textPayload="Studio Curve Export Arial";
            CHECK_TRUE(session.ExecuteCommand("commit_prop",fontEdit));
            EditorCommandPayload glyphEdit{};
            glyphEdit.propPath="MotionText/Content";
            glyphEdit.textPayload="H";
            CHECK_TRUE(session.ExecuteCommand("commit_prop",glyphEdit));
            EditorCommandPayload exportCurve{};
            exportCurve.assetPath="OutlinedCurve.json";
            CHECK_TRUE(session.ExecuteCommand("motion_export_lottie",exportCurve));
            std::ifstream exported(project.path/"OutlinedCurve.json",std::ios::binary);
            CHECK_TRUE(exported.good());
            const std::string lottie((std::istreambuf_iterator<char>(exported)),std::istreambuf_iterator<char>{});
            CHECK_TRUE(lottie.find("\"nm\":\"Outlined path text\"")!=std::string::npos);
            CHECK_TRUE(session.ExecuteCommand("undo") && session.ExecuteCommand("undo"));
        }
    }
#endif

    // Real v7-encoded minimal source, through the product importer, not a builder fixture.
    std::vector<std::uint8_t> riv{'R','I','V','E',7,0,0,0};
    const auto u=[&](unsigned n){while(n>=128u){riv.push_back(static_cast<std::uint8_t>(128u|(n&127u)));n>>=7;}riv.push_back(static_cast<std::uint8_t>(n));};
    const auto f=[&](unsigned k,float value){
        u(k);const auto* raw=reinterpret_cast<const std::uint8_t*>(&value);
        riv.insert(riv.end(),raw,raw+sizeof value);
    };
    u(1);f(7,120);f(8,80);u(0);
    u(3);u(5);u(0);u(0);
    for(unsigned kind:{8u,51u,52u}){
        u(kind);u(5);u(1);f(20,80);f(21,40);
        if(kind!=8u){u(125);u(5);}
        if(kind==52u)f(127,0.4f);
        u(0);
    }
    // Text object, one styled UTF-8 value run, and solid fill.
    u(134);u(5);u(0);f(13,11);f(14,34);u(377);u(1);u(0);
    u(135);u(5);u(5);u(272);u(7);u(268);u(5);
    riv.insert(riv.end(),{'T','i','t','l','e'});u(0);
    u(573);u(5);u(5);f(274,18);u(0);
    u(20);u(5);u(7);u(0);
    u(18);u(5);u(8);u(37);riv.insert(riv.end(),{0x77,0x44,0x11,0xff});u(0);
    source=project.path/"Procedural.riv";
    {
        std::ofstream file(source,std::ios::binary);
        CHECK_TRUE(static_cast<bool>(file.write(reinterpret_cast<const char*>(riv.data()),static_cast<std::streamsize>(riv.size()))));
    }
    payload.assetPath=source.string();
    CHECK_TRUE(session.ExecuteCommand("motion_import_rive",payload));
    CHECK_TRUE(DecodeAmobFromFile(project.path/"Motion/Procedural.amob",imported,&error));
    const auto& procedural=imported.View();
    CHECK_TRUE(procedural.paths.size()==3u);
    CHECK_TRUE(procedural.paths[0].kind==MotionPathKind::Points && procedural.paths[0].closed && procedural.paths[0].verticesRange.count==3u);
    CHECK_TRUE(procedural.paths[1].kind==MotionPathKind::Points && procedural.paths[1].closed && procedural.paths[1].verticesRange.count==5u);
    CHECK_TRUE(procedural.paths[2].kind==MotionPathKind::Points && procedural.paths[2].closed && procedural.paths[2].verticesRange.count==10u);
    const auto& tip=procedural.pathVertices[procedural.paths[0].verticesRange.offset];
    CHECK_TRUE(tip.x==0.0f && tip.y==-20.0f);
    CHECK_TRUE(procedural.texts.size()==1u);
    const auto& title=procedural.texts[0];
    CHECK_TRUE(procedural.ResolveString(title.text)=="Title" && title.fontSize==18.0f &&
        title.argb==0xff114477u && title.origin==0u);
    CHECK_TRUE(procedural.nodes[title.ownerNodeIdx].x==11.0f && procedural.nodes[title.ownerNodeIdx].y==34.0f);
    return 0;
}
