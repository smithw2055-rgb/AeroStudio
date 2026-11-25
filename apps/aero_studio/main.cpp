#include "aero_studio/bindings/StudioWorkbenchSession.hpp"

#include <cstdio>
#include <cstdlib>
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
        } else if (std::strcmp(argv[i], "--dpi-scale") == 0 && i + 1 < argc) {
            char* endPtr = nullptr;
            const float parsed = std::strtof(argv[++i], &endPtr);
            if (endPtr != nullptr && *endPtr == '\0' && parsed > 0.0f) {
                cfg.enableHighDpi = true;
                cfg.dpiScale = parsed;
            }
        } else if (std::strcmp(argv[i], "--no-high-dpi") == 0) {
            cfg.enableHighDpi = false;
            cfg.dpiScale = 1.0f;
        } else if (std::strcmp(argv[i], "--lang") == 0 && i + 1 < argc) {
            cfg.initialLanguage = argv[++i];
        } else if (std::strcmp(argv[i], "--rhi-backend") == 0 && i + 1 < argc) {
            const char* mode = argv[++i];
            if (std::strcmp(mode, "gl") == 0 || std::strcmp(mode, "opengl") == 0 || std::strcmp(mode, "opengl33") == 0) {
                cfg.rhiBackend = aero_studio::RhiBackendPreference::OpenGL33;
                cfg.preferSoftwareRasterizer = false;
            } else if (std::strcmp(mode, "software") == 0 || std::strcmp(mode, "sw") == 0) {
                cfg.rhiBackend = aero_studio::RhiBackendPreference::Software;
                cfg.preferSoftwareRasterizer = true;
            } else {
                cfg.rhiBackend = aero_studio::RhiBackendPreference::Auto;
            }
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
            "[AeroStudio] Headless smoke OK (%ux%u, dpi=%.0f%%, lang=%s, rhi=%s, project=%s, entities=%zu)\n",
            cfg.windowWidth,
            cfg.windowHeight,
            studio.WindowDpiScale() * 100.0f,
            studio.ActiveLanguageCode().c_str(),
            studio.ViewportRhi().BackendName(),
            projectDir.filename().string().c_str(),
            studio.ActiveScene().Entities().size());
        return 0;
    }

    (void)studio.RunDesktopLoop();
    return 0;
}
