int TestMotionSvgPaintedMasks() {
    using namespace aero_studio;
    using namespace aero::motion;
    const ScopedTempDir project("motion_svg_painted_masks");
    const auto source=project.path/"Painted.svg";
    CHECK_TRUE(aero_studio::detail::WriteFileUtf8(source,R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="120" height="80">
      <defs>
        <mask id="softA" maskUnits="userSpaceOnUse" x="11" y="10" width="40" height="20" style="mask-type:alpha">
          <rect width="60" height="50" fill="black" opacity="0.5"/>
        </mask>
        <mask id="softL" maskUnits="userSpaceOnUse" x="61" y="10" width="40" height="20">
          <circle cx="80" cy="24" r="30" fill="#ff0000" fill-opacity="0.5"/>
        </mask>
        <mask id="unsupported"><rect width="30" height="30"/><rect width="10" height="10"/></mask>
        <mask id="cycleA" maskUnits="userSpaceOnUse" x="80" y="64" width="30" height="10">
          <rect x="80" y="64" width="30" height="10" fill="white" mask="url(#cycleB)"/>
        </mask>
        <mask id="cycleB" maskUnits="userSpaceOnUse" x="80" y="64" width="30" height="10">
          <rect x="80" y="64" width="30" height="10" fill="white" mask="url(#cycleA)"/>
        </mask>
      </defs>
      <rect id="A" width="62" height="56" fill="green" mask="url(#softA)"/>
      <rect id="L" x="60" width="57" height="56" fill="red" mask="url(#softL)"/>
      <rect id="Warn" y="64" width="22" height="10" mask="url(#unsupported)"/>
      <rect id="CycleWarn" x="80" y="64" width="22" height="10" mask="url(#cycleA)"/>
    </svg>)svg"));
    WorkbenchConfig cfg{};
    cfg.studioRootDir=AEROSTUDIO_ROOT_DIR; cfg.stdlibDllPath=AEROGUI_STDLIB_DLL_PATH;
    cfg.headless=true; cfg.autoSpawnEngineDaemon=false; cfg.preferSoftwareRasterizer=true;
    cfg.uiBackend=aero::RequestedBackend::Software; cfg.preferencesPathOverride=project.path/"prefs";
    StudioWorkbenchSession session(cfg);
    std::string error;
    CHECK_TRUE(session.InitializeUI(&error) && session.OpenProject(project.path,&error));
    EditorCommandPayload payload{};
    payload.assetPath=source.string();
    payload.SetExtraString("targetFolder","Motion");
    payload.SetExtraBool("openAfterImport",false);
    CHECK_TRUE(session.ExecuteCommand("motion_import_rive",payload));
    auto owner=std::make_shared<MotionDocumentOwner>();
    CHECK_TRUE(DecodeAmobFromFile(project.path/"Motion/Painted.amob",*owner,&error));
    CHECK_TRUE(owner->View().clipRefs.size()==4u && owner->View().clipRefs[0].maskMode==MotionMaskMode::Geometric &&
               owner->View().clipRefs[1].maskMode==MotionMaskMode::Alpha &&
               owner->View().clipRefs[3].maskMode==MotionMaskMode::Luminance);
    CHECK_TRUE(std::any_of(session.ConsoleEntries().begin(),session.ConsoleEntries().end(),[](const auto& row) {
        return row.message.find("requires supported filled geometry, local paints and an explicit userSpaceOnUse region")!=std::string::npos &&
            row.message.find("artwork imported without this mask")!=std::string::npos;
    }));
    CHECK_TRUE(std::any_of(session.ConsoleEntries().begin(),session.ConsoleEntries().end(),[](const auto& row) {
        return row.message.find("Cyclic or too-deep SVG mask-source reference")!=std::string::npos;
    }));
    aero::VisualWorld world;
    const auto view=aero::motion::CreateMotionSceneNode(world);
    world.SetRoot(view);
    CHECK_TRUE(world.SetSize(view,120.0f,80.0f) && aero::motion::SetMotionDocumentByIndex(world, view,owner,0u,kMotionInvalidIndex));
    world.UpdateLayout(120,80);
    aero::PagedRenderTree tree;
    tree.SetUseGpuVectorStencil(true);
    aero::VisualRenderAdapter adapter;
    (void)adapter.BuildPagedRenderTree(world,nullptr,tree,nullptr);
    std::vector<std::uint8_t> rgba;
    aero::SoftwareRasterizer::RasterizeTreeToRgba8(tree,120,80,rgba,aero::Color{0,0,0,0});
    CHECK_TRUE(rgba.size()==120u*80u*4u);
    const auto at=[&](std::size_t x,std::size_t y) {return static_cast<int>(rgba[(y*120u+x)*4u+3u]);};
    CHECK_TRUE(std::abs(at(20,20)-128)<=2 && std::abs(at(80,20)-27)<=2);
    CHECK_TRUE(at(9,20)==0 && at(20,32)==0 && at(100,32)==0);
    return 0;
}
