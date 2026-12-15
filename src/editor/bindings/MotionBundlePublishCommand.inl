// Registered in StudioWorkbenchSession::RegisterDefaultCommands.
    reg("motion_publish_runtime_bundle", [this](const EditorCommandPayload& payload) {
        namespace fs = std::filesystem;
        const auto fail = [this](std::string message) {
            AppendConsoleLog(ConsoleSeverity::Error, "MotionPublish", std::move(message));
            return false;
        };
        if (!motionEditor_.IsLoaded() || motionEditor_.IsAnim2d()) {
            return fail("Open a native .amob motion document before publishing.");
        }
        publish::MotionBundleRequest request{};
        request.projectRoot = assetDb_.ProjectRoot();
        if (request.projectRoot.empty()) return fail("Open the project that owns this motion and its assets.");
        if (!payload.assetPath.empty()) {
            request.destination = U8Path(payload.assetPath);
            if (!request.destination.is_absolute()) {
                request.destination = request.projectRoot / request.destination;
            }
        } else {
            if (config_.headless) return fail("Specify a new destination folder using assetPath.");
#ifdef _WIN32
            fs::path parent;
            const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            IFileOpenDialog* dialog = nullptr;
            if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))) &&
                dialog != nullptr) {
                DWORD options = 0;
                if (SUCCEEDED(dialog->GetOptions(&options))) {
                    (void)dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
                }
                (void)dialog->SetTitle(L"Choose where to create the Motion Runtime Bundle");
                if (SUCCEEDED(dialog->Show(static_cast<HWND>(cursorManager_.AttachedWindowHandle())))) {
                    IShellItem* item = nullptr;
                    if (SUCCEEDED(dialog->GetResult(&item)) && item != nullptr) {
                        PWSTR path = nullptr;
                        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path != nullptr) {
                            parent = fs::path(path);
                            CoTaskMemFree(path);
                        }
                        item->Release();
                    }
                }
                dialog->Release();
            }
            if (SUCCEEDED(init)) CoUninitialize();
            if (parent.empty()) return false;
            const auto base = activeMotionPath_.stem().empty()
                ? fs::path("Animation").native() : activeMotionPath_.stem().native();
            request.destination = parent / (base + U8Path(".motionbundle").native());
            std::error_code ec;
            for (unsigned serial = 2; fs::exists(request.destination, ec) && !ec; ++serial) {
                if (serial == 1000) return fail("Choose a different destination for the motion bundle.");
                request.destination = parent / (base + U8Path("-" + std::to_string(serial) + ".motionbundle").native());
            }
            if (ec) return fail("Could not inspect the selected publish folder.");
#else
            return fail("Specify a new destination folder using assetPath.");
#endif
        }
        std::string error;
        if (!motionEditor_.ExportAmobBytes(request.amobBytes, &error)) {
            return fail(error.empty() ? "Could not snapshot the active .amob." : error);
        }
        const auto result = publish::PublishMotionBundle(request);
        if (!result.ok) return fail(result.error);
        for (const auto& warning : result.warnings) {
            AppendConsoleLog(ConsoleSeverity::Warn, "MotionPublish", warning);
        }
        AppendConsoleLog(ConsoleSeverity::Info, "MotionPublish",
            "Published " + ToUtf8GenericStr(request.destination));
        return true;
    });
