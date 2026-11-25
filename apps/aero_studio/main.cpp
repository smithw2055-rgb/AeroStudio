#include "aero_studio/bindings/StudioWorkbenchSession.hpp"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

int main(int argc, char** argv) {
    aero_studio::WorkbenchConfig cfg{};
    std::filesystem::path projectDir = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples" / "3d_physics_playground";
    bool headlessSmoke = false;

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--headless-smoke") == 0) {
            headlessSmoke = true;
            cfg.headless = true;
            cfg.preferSoftwareRasterizer = true;
        } else if (std::strcmp(argv[i], "--project") == 0 && i + 1 < argc) {
            projectDir = argv[++i];
        }
    }

    aero_studio::StudioWorkbenchSession studio(cfg);
    std::string err;
    if (!studio.InitializeUI(&err)) {
        std::fprintf(stderr, "[AeroStudio] Failed to initialize self-hosted UI: %s\n", err.c_str());
        return 1;
    }
    if (!studio.OpenProject(projectDir, &err)) {
        std::fprintf(stderr, "[AeroStudio] Failed to open project '%s': %s\n", projectDir.string().c_str(), err.c_str());
        return 1;
    }

    if (headlessSmoke) {
        for (int f = 0; f < 5; ++f) {
            studio.StepFrame(1.0f / 60.0f);
        }
        std::vector<std::uint8_t> rgba;
        if (!studio.AppHost().RenderHeadlessRgba(cfg.windowWidth, cfg.windowHeight, rgba)) {
            std::fprintf(stderr, "[AeroStudio] Headless smoke render failed\n");
            return 1;
        }
        std::printf(
            "[AeroStudio] Headless smoke OK (%ux%u, project=%s, entities=%zu)\n",
            cfg.windowWidth,
            cfg.windowHeight,
            projectDir.filename().string().c_str(),
            studio.ActiveScene().Entities().size());
        return 0;
    }

    (void)studio.RunDesktopLoop();
    return 0;
}
