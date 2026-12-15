    reg("motion_add_image_mesh", [this](const EditorCommandPayload& payload) {
        if (motionStageMode_!=MotionStageMode::Design || motionInteractivePreview_ ||
            !motionEditor_.IsLoaded() || motionEditor_.IsAnim2d()) return false;
        const auto report=[this](const char* text) {
            AppendConsoleLog(ConsoleSeverity::Warn,"Image Mesh",text);
            if (const auto root=appHost_.RootScriptObject(); root.valid())
                (void)appHost_.InvokeScriptMethod(root,"HostShowViewportToast",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{text}}}});
            return false;
        };
        namespace fs=std::filesystem;
        std::error_code ec;
        if (assetDb_.ProjectRoot().empty()) return report("Open a project to create an Image Mesh.");
        const auto project=fs::canonical(assetDb_.ProjectRoot(),ec);
        if (ec) return report("Could not resolve the project folder.");
        const auto raw=payload.assetPath.empty()?payload.textPayload:payload.assetPath;
        fs::path chosen=U8Path(raw);
        if (chosen.empty()) {
            if (config_.headless) return report("Provide a project-relative texture assetPath.");
#ifdef _WIN32
            const HRESULT init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE);
            IFileOpenDialog* dialog=nullptr;
            HRESULT hr=CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog));
            if (SUCCEEDED(hr) && dialog) {
                DWORD options=0;
                if (SUCCEEDED(dialog->GetOptions(&options)))
                    (void)dialog->SetOptions(options|FOS_FORCEFILESYSTEM|FOS_FILEMUSTEXIST|FOS_PATHMUSTEXIST);
                const COMDLG_FILTERSPEC filters[]={{L"Project textures",L"*.png;*.jpg;*.jpeg"}};
                (void)dialog->SetFileTypes(1,filters);
                (void)dialog->SetTitle(L"Choose an existing project texture");
                IShellItem* folder=nullptr;
                if (SUCCEEDED(SHCreateItemFromParsingName(project.c_str(),nullptr,IID_PPV_ARGS(&folder))) && folder) {
                    (void)dialog->SetFolder(folder);
                    folder->Release();
                }
                hr=dialog->Show(static_cast<HWND>(cursorManager_.AttachedWindowHandle()));
                if (SUCCEEDED(hr)) {
                    IShellItem* item=nullptr;
                    hr=dialog->GetResult(&item);
                    if (SUCCEEDED(hr) && item) {
                        PWSTR path=nullptr;
                        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&path)) && path) chosen=fs::path(path);
                        CoTaskMemFree(path);
                        item->Release();
                    }
                }
                dialog->Release();
            }
            if (SUCCEEDED(init)) CoUninitialize();
            if (hr==HRESULT_FROM_WIN32(ERROR_CANCELLED)) return true;
#else
            return report("Provide a project-relative texture path; the native picker is not available.");
#endif
        } else if (chosen.has_root_path() ||
            std::any_of(chosen.begin(),chosen.end(),[](const fs::path& part){return part=="..";})) {
            return report("Choose a project-relative texture path.");
        }
        if (chosen.empty()) return report("No project texture was selected.");
        const auto full=fs::canonical(chosen.is_absolute()?chosen:project/chosen,ec);
        if (ec || !fs::is_regular_file(full,ec) || ec) return report("The selected texture does not exist.");
        const auto relative=full.lexically_relative(project);
        if (relative.empty() || relative.has_root_path() || *relative.begin()=="..")
            return report("Choose a texture inside the current project.");
        const auto path=ToUtf8GenericStr(relative);
        const auto* asset=assetDb_.FindByRelativePath(path);
        if (!asset || asset->kind!=AssetKind::Texture)
            return report("Select an existing project texture registered in the Asset Browser.");
        auto extension=ToUtf8GenericStr(relative.extension());
        for (auto& ch:extension) ch=static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (extension!=".png" && extension!=".jpg" && extension!=".jpeg")
            return report("Image Mesh supports PNG or JPEG textures.");
        aero::DecodedImage image{};
        if (!aero::DecodeImageFromFile(ToUtf8GenericStr(full),image,nullptr) || !image.Valid())
            return report("Could not decode this image.");
        float bw=0.0f,bh=0.0f;
        if (!motionEditor_.GetArtboardSize(bw,bh) || bw<=0.0f || bh<=0.0f)
            return report("Choose an artboard with valid dimensions.");
        const float w=static_cast<float>(image.width), h=static_cast<float>(image.height);
        const float fit=(std::min)({1.0f, bw*0.75f/w,bh*0.75f/h});
        if (!motionEditor_.AddImageMesh(0u,ToUtf8GenericStr(relative.stem()),path,bw*0.5f,bh*0.5f,w*fit,h*fit))
            return report("Could not create a textured mesh for this image.");
        inspectorShowingAsset_=false;
        inspectorShowingMotionState_=false;
        motionToolId_="points";
        motionPointPointer_={};
        SyncMotionStageToUi();
        SyncAfterMotionPointEdit();
        return true;
    });



    reg("motion_optimize_image_mesh", [this](const EditorCommandPayload& payload) {
        if (motionStageMode_!=MotionStageMode::Design || motionInteractivePreview_ ||
            !motionEditor_.IsLoaded() || motionEditor_.IsAnim2d()) return false;
        const auto node=static_cast<std::uint32_t>(payload.GetExtraInt("nodeIndex",
            static_cast<int>(motionEditor_.SelectedNodeIndex())));
        if (node==MOTION_EDITOR_INVALID_INDEX || IsMotionNodeLocked(node)) return false;
        std::uint32_t flips=0u;
        if (!motionEditor_.OptimizeImageMeshTriangulation(node,0u,&flips)) return false;
        const auto label=flips ? "Optimized "+std::to_string(flips)+" interior mesh edges."
            : std::string("No eligible interior edges can improve triangulation.");
        if (const auto root=appHost_.RootScriptObject(); root.valid()) {
            (void)appHost_.InvokeScriptMethod(root,"HostShowViewportToast",
                {aero::UnifiedValue{aero::StringValue{std::string_view{label}}}});
        }
        if (flips) {
            (void)motionEditor_.SelectNode(node);
            motionPointPointer_={};
            SyncAfterMotionPointEdit();
        }
        return true;
    });


    reg("motion_set_image_mesh_uv", [this](const EditorCommandPayload& payload) {
        if (motionStageMode_!=MotionStageMode::Design || motionInteractivePreview_ ||
            !motionEditor_.IsLoaded() || motionEditor_.IsAnim2d()) return false;
        const auto node=static_cast<std::uint32_t>(payload.GetExtraInt("nodeIndex",-1));
        const auto mesh=static_cast<std::uint32_t>(payload.GetExtraInt("meshIndex",0));
        const auto vertex=static_cast<std::uint32_t>(payload.GetExtraInt("vertexIndex",-1));
        if (node==MOTION_EDITOR_INVALID_INDEX || IsMotionNodeLocked(node)) return false;
        if (!motionEditor_.SetImageMeshPointUv(node,mesh,vertex,static_cast<float>(payload.GetExtraDouble("u",-1)),
            static_cast<float>(payload.GetExtraDouble("v",-1)))) {
            AppendConsoleLog(ConsoleSeverity::Warn,"Image Mesh","UV edit would collapse or invert a texture triangle, or leave the 0–1 range.");
            return false;
        }
        SyncAfterMotionPointEdit();
        return true;
    });

    reg("motion_unwrap_image_mesh", [this](const EditorCommandPayload& payload) {
        if (motionStageMode_!=MotionStageMode::Design || motionInteractivePreview_ || !motionEditor_.IsLoaded() || motionEditor_.IsAnim2d()) return false;
        const auto node=static_cast<std::uint32_t>(payload.GetExtraInt("nodeIndex",-1));
        if (node==MOTION_EDITOR_INVALID_INDEX || IsMotionNodeLocked(node)) return false;
        if (!motionEditor_.UnwrapImageMeshPlanar(node,0u)) {
            AppendConsoleLog(ConsoleSeverity::Warn,"Image Mesh","Planar unwrap requires non-overlapping manifold charts (up to 2,048 faces and 256 charts).");
            return false;
        }
        SyncAfterMotionPointEdit();
        return true;
    });


    reg("motion_cut_image_mesh_uv_seam", [this](const EditorCommandPayload& payload) {
        if (motionStageMode_!=MotionStageMode::Design || motionInteractivePreview_ || !motionEditor_.IsLoaded() || motionEditor_.IsAnim2d()) return false;
        const auto node=static_cast<std::uint32_t>(payload.GetExtraInt("nodeIndex",-1));
        const auto a=static_cast<std::uint32_t>(payload.GetExtraInt("vertexA",-1));
        const auto b=static_cast<std::uint32_t>(payload.GetExtraInt("vertexB",-1));
        if (node==MOTION_EDITOR_INVALID_INDEX || IsMotionNodeLocked(node)) return false;
        if (!motionEditor_.UnwrapImageMeshWithSeams(node,0u,{{a,b}})) return false;
        motionPointPointer_={};
        SyncAfterMotionPointEdit();
        return true;
    });

