#include "aero_studio/bindings/StudioWorkbenchSession.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

#ifdef _WIN32
#include <windows.h>
#endif

#define CHECK_TRUE(cond)                                                                      \
    do {                                                                                      \
        if (!(cond)) {                                                                        \
            std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << " -> " << #cond << "\n"; \
            return 1;                                                                         \
        }                                                                                     \
    } while (0)

namespace {

int RunProcessExitCode(const std::wstring& cmdLine) {
#ifdef _WIN32
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::wstring mutableCmd = cmdLine;
    if (!CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        return -1;
    }
    WaitForSingleObject(pi.hProcess, 60000);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return static_cast<int>(exitCode);
#else
    (void)cmdLine;
    return 0;
#endif
}

int TestSelfHostedWorkbenchHeadlessSession() {
    using namespace aero_studio;

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.windowWidth = 1440u;
    cfg.windowHeight = 900u;

    StudioWorkbenchSession session(cfg);
    std::string initErr;
    if (!session.InitializeUI(&initErr)) {
        std::cerr << "[FAIL] InitializeUI failed: " << initErr << "\n";
        return 1;
    }

    const std::filesystem::path hudProj = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples/hud_ui_workbench";
    std::string openErr;
    if (!session.OpenProject(hudProj, &openErr)) {
        std::cerr << "[FAIL] OpenProject(hud_ui_workbench) failed: " << openErr << "\n";
        return 1;
    }
    session.StepFrame(0.016f);

    // Pure UI project defaults to StandaloneUiPreviewRunner (no external engine host required)
    CHECK_TRUE(!session.HasExternalRuntimeConnected());
    CHECK_TRUE(!session.ActiveXamlPath().empty());

    // Schema DOM Outliner & Inspector mutations + Undo/Redo
    CHECK_TRUE(session.ExecuteCommand("create_empty"));
    const std::uint64_t createdId = session.SelectedEntityId();
    CHECK_TRUE(createdId != 0u && session.SchemaDoc().NodeExists(createdId));
    CHECK_TRUE(session.TranslateSelectedEntities(2.0f, 1.0f, -0.5f));
    CHECK_TRUE(session.ExecuteCommand("undo"));
    CHECK_TRUE(session.ExecuteCommand("redo"));

    // Interactive Pure UI Play Mode via StandaloneUiPreviewRunner + GameViewport pointer forwarding
    CHECK_TRUE(session.ExecuteCommand("play"));
    CHECK_TRUE(session.ActiveRuntimeBridge().IsRunning());
    session.StepFrame(0.016f);

    EditorCommandPayload ptrDown{};
    ptrDown.pointerX = 0.2f;
    ptrDown.pointerY = 0.5f;
    ptrDown.button = 0;
    ptrDown.extras["hasPointer"] = "1";
    CHECK_TRUE(session.ExecuteCommand("game_viewport_pointer_down", ptrDown));
    CHECK_TRUE(session.ExecuteCommand("game_viewport_pointer_up", ptrDown));

    CHECK_TRUE(session.ExecuteCommand("pause"));
    CHECK_TRUE(session.ActiveRuntimeBridge().IsPaused());
    CHECK_TRUE(session.ExecuteCommand("step"));
    CHECK_TRUE(session.ExecuteCommand("stop"));
    CHECK_TRUE(!session.ActiveRuntimeBridge().IsRunning());

    // Themes & 4-Language Localization (LTR + RTL Arabic)
    CHECK_TRUE(session.SetTheme("Midnight", false));
    CHECK_TRUE(session.SetTheme("Light", false));
    CHECK_TRUE(session.SetTheme("DarkSlate", false));

    CHECK_TRUE(session.SetLanguage("zh"));
    CHECK_TRUE(session.SetLanguage("jp"));
    CHECK_TRUE(session.SetLanguage("ar"));
    CHECK_TRUE(session.SetLanguage("en"));

    // Dock Layout Presets & Persistence
    CHECK_TRUE(session.ApplyLayoutPreset("ui"));
    CHECK_TRUE(session.ApplyLayoutPreset("scripting"));
    const auto layoutTmp = std::filesystem::temp_directory_path() / "aerostudio_decoupled_tests/layout_test.cfg";
    CHECK_TRUE(session.SaveDockLayout(layoutTmp));
    CHECK_TRUE(session.RestoreDockLayout(layoutTmp));
    return 0;
}

int TestAeroStudioCliModes() {
#ifdef _WIN32
    const std::filesystem::path cliExe(AEROSTUDIO_CLI_EXE);
    if (!std::filesystem::exists(cliExe)) {
        std::cerr << "[FAIL] CLI executable missing: " << cliExe.string() << "\n";
        return 1;
    }
    const std::filesystem::path hudProj = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples/hud_ui_workbench";
    const std::filesystem::path cliOut = std::filesystem::temp_directory_path() / "aerostudio_decoupled_tests/cli_out";
    std::error_code ec;
    std::filesystem::remove_all(cliOut, ec);

    // 1. --headless-smoke on pure UI project
    const std::wstring smokeCmd =
        L"\"" + cliExe.wstring() + L"\" --headless-smoke --project \"" + hudProj.wstring() + L"\"";
    CHECK_TRUE(RunProcessExitCode(smokeCmd) == 0);

    // 2. --export-aot
    const std::wstring aotCmd =
        L"\"" + cliExe.wstring() + L"\" --export-aot \"" + (cliOut / "aot").wstring() +
        L"\" --preset release --project \"" + hudProj.wstring() + L"\"";
    CHECK_TRUE(RunProcessExitCode(aotCmd) == 0);
    CHECK_TRUE(std::filesystem::exists(cliOut / "aot/cooked_assets/game.aeropak"));
#endif
    return 0;
}

} // namespace

int main() {
    if (int rc = TestSelfHostedWorkbenchHeadlessSession(); rc != 0) return rc;
    if (int rc = TestAeroStudioCliModes(); rc != 0) return rc;
    std::cout << "[PASS] studio_workbench_e2e_tests passed all checks.\n";
    return 0;
}
