#define NOMINMAX
#include <d3d11.h>
#include <tchar.h>
#include <windows.h>

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <iomanip>
#include <numeric>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "Academy.h"
#include "Data.h"
#include "Simulator.h"
#include "TransferMarket.h"

// DirectX 11 globals
static ID3D11Device*           g_pd3dDevice = nullptr;
static ID3D11DeviceContext*    g_pd3dDeviceContext = nullptr;
static IDXGISwapChain*         g_pSwapChain = nullptr;
static bool                    g_SwapChainOccluded = false;
static UINT                    g_ResizeWidth = 0, g_ResizeHeight = 0;
static ID3D11RenderTargetView* g_mainRenderTargetView = nullptr;

static bool CreateDeviceD3D(HWND hWnd);
static void CleanupDeviceD3D();
static void CreateRenderTarget();
static void CleanupRenderTarget();
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

static LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        return true;

    switch (msg) {
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED) return 0;
        g_ResizeWidth = (UINT)LOWORD(lParam);
        g_ResizeHeight = (UINT)HIWORD(lParam);
        return 0;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) return 0;
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static bool CreateDeviceD3D(HWND hWnd) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = 0;
    sd.BufferDesc.Height = 0;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hWnd;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    UINT createDeviceFlags = 0;
    D3D_FEATURE_LEVEL featureLevel;
    const D3D_FEATURE_LEVEL featureLevelArray[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
    HRESULT res = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, createDeviceFlags,
        featureLevelArray, 2, D3D11_SDK_VERSION, &sd,
        &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);
    if (res == DXGI_ERROR_UNSUPPORTED) {
        res = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_WARP, nullptr, createDeviceFlags,
            featureLevelArray, 2, D3D11_SDK_VERSION, &sd,
            &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);
    }
    if (res != S_OK) return false;
    CreateRenderTarget();
    return true;
}

static void CleanupDeviceD3D() {
    CleanupRenderTarget();
    if (g_pSwapChain) { g_pSwapChain->Release(); g_pSwapChain = nullptr; }
    if (g_pd3dDeviceContext) { g_pd3dDeviceContext->Release(); g_pd3dDeviceContext = nullptr; }
    if (g_pd3dDevice) { g_pd3dDevice->Release(); g_pd3dDevice = nullptr; }
}

static void CreateRenderTarget() {
    ID3D11Texture2D* pBackBuffer = nullptr;
    g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
    if (pBackBuffer) {
        g_pd3dDevice->CreateRenderTargetView(pBackBuffer, nullptr, &g_mainRenderTargetView);
        pBackBuffer->Release();
    }
}

static void CleanupRenderTarget() {
    if (g_mainRenderTargetView) { g_mainRenderTargetView->Release(); g_mainRenderTargetView = nullptr; }
}

// ============================================================
// F1 THEME & UI HELPERS
// ============================================================
static ImVec4 getTeamColor(const std::string& name) {
    if (name == "Mercedes")     return ImVec4(0.00f, 0.82f, 0.72f, 1.0f);
    if (name == "Ferrari")      return ImVec4(0.90f, 0.12f, 0.16f, 1.0f);
    if (name == "Red Bull")     return ImVec4(0.22f, 0.45f, 0.92f, 1.0f);
    if (name == "McLaren")      return ImVec4(1.00f, 0.52f, 0.08f, 1.0f);
    if (name == "Racing Bulls") return ImVec4(0.38f, 0.65f, 0.98f, 1.0f);
    if (name == "Alpine")       return ImVec4(0.92f, 0.35f, 0.68f, 1.0f);
    if (name == "Haas")         return ImVec4(0.78f, 0.78f, 0.82f, 1.0f);
    if (name == "Audi")         return ImVec4(0.85f, 0.22f, 0.28f, 1.0f);
    if (name == "Williams")     return ImVec4(0.10f, 0.55f, 0.95f, 1.0f);
    if (name == "Aston Martin") return ImVec4(0.05f, 0.62f, 0.44f, 1.0f);
    if (name == "Cadillac")     return ImVec4(0.86f, 0.70f, 0.25f, 1.0f);
    return ImVec4(0.7f, 0.7f, 0.7f, 1.0f);
}

static ImVec4 getTireColor(TireCompound c) {
    switch (c) {
    case TireCompound::Soft:   return ImVec4(0.92f, 0.20f, 0.20f, 1.0f);
    case TireCompound::Medium: return ImVec4(0.96f, 0.80f, 0.15f, 1.0f);
    case TireCompound::Hard:   return ImVec4(0.90f, 0.92f, 0.96f, 1.0f);
    case TireCompound::Inter:  return ImVec4(0.20f, 0.82f, 0.35f, 1.0f);
    case TireCompound::Wet:    return ImVec4(0.20f, 0.60f, 0.98f, 1.0f);
    }
    return ImVec4(0.8f, 0.8f, 0.8f, 1.0f);
}

static void applyF1DarkTheme() {
    ImGui::StyleColorsDark();
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 6.0f;
    s.ChildRounding = 8.0f;
    s.FrameRounding = 5.0f;
    s.GrabRounding = 5.0f;
    s.TabRounding = 6.0f;
    s.FramePadding = ImVec2(10.0f, 6.0f);
    s.ItemSpacing = ImVec2(10.0f, 8.0f);
    s.WindowPadding = ImVec2(14.0f, 14.0f);

    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg]         = ImVec4(0.06f, 0.07f, 0.10f, 1.0f);
    c[ImGuiCol_ChildBg]          = ImVec4(0.09f, 0.11f, 0.15f, 1.0f);
    c[ImGuiCol_PopupBg]          = ImVec4(0.10f, 0.12f, 0.17f, 1.0f);
    c[ImGuiCol_Border]           = ImVec4(0.18f, 0.22f, 0.30f, 1.0f);
    c[ImGuiCol_FrameBg]          = ImVec4(0.13f, 0.16f, 0.22f, 1.0f);
    c[ImGuiCol_FrameBgHovered]   = ImVec4(0.19f, 0.23f, 0.31f, 1.0f);
    c[ImGuiCol_FrameBgActive]    = ImVec4(0.24f, 0.28f, 0.38f, 1.0f);
    c[ImGuiCol_Button]           = ImVec4(0.16f, 0.20f, 0.28f, 1.0f);
    c[ImGuiCol_ButtonHovered]    = ImVec4(0.24f, 0.29f, 0.40f, 1.0f);
    c[ImGuiCol_ButtonActive]     = ImVec4(0.88f, 0.08f, 0.08f, 1.0f);
    c[ImGuiCol_Tab]              = ImVec4(0.11f, 0.13f, 0.18f, 1.0f);
    c[ImGuiCol_TabHovered]       = ImVec4(0.80f, 0.10f, 0.12f, 0.85f);
    c[ImGuiCol_TabSelected]      = ImVec4(0.86f, 0.07f, 0.09f, 1.0f);
    c[ImGuiCol_Header]           = ImVec4(0.20f, 0.25f, 0.35f, 0.8f);
    c[ImGuiCol_HeaderHovered]    = ImVec4(0.86f, 0.07f, 0.09f, 0.55f);
    c[ImGuiCol_HeaderActive]     = ImVec4(0.86f, 0.07f, 0.09f, 0.85f);
    c[ImGuiCol_TableHeaderBg]    = ImVec4(0.12f, 0.15f, 0.21f, 1.0f);
    c[ImGuiCol_TableRowBg]       = ImVec4(0.08f, 0.10f, 0.14f, 1.0f);
    c[ImGuiCol_TableRowBgAlt]    = ImVec4(0.10f, 0.12f, 0.17f, 1.0f);
    c[ImGuiCol_PlotHistogram]    = ImVec4(0.88f, 0.08f, 0.08f, 1.0f);
}

static bool accentButton(const char* label, const ImVec2& size = ImVec2(0, 0)) {
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.84f, 0.06f, 0.08f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.95f, 0.15f, 0.15f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.68f, 0.04f, 0.05f, 1.0f));
    bool clicked = ImGui::Button(label, size);
    ImGui::PopStyleColor(3);
    return clicked;
}

// ============================================================
// APPLICATION STATE
// ============================================================
enum class AppScreen { TeamSelect, Dashboard, EndOfSeason };

struct AppState {
    AppScreen screen = AppScreen::TeamSelect;
    size_t selectedTeamIdx = 0;
    size_t playerIdx = 0;
    int season = 1;
    size_t raceIdx = 0;
    std::mt19937 rng{42};

    std::vector<std::string> rndLogs;
    std::vector<std::string> academyLogs;
    std::vector<std::string> transferLogs;

    int transferTargetSeat = 2;
    int transferContractYears = 2;
    bool transferSalaryBoost = false;
    char transferSearchBuf[64] = "";

    bool hasRaceSession = false;
    RaceSession raceSession;
    int startTire1 = 1; // 0=S, 1=M, 2=H, 3=I
    int startTire2 = 1;
    bool raceAutoPlaying = false;
    double autoPlayTimer = 0.0;

    bool showEndOfSeason = false;
    SeasonSummary seasonSummary;
    int activeTabRequest = -1; // programmatically focus a tab
    bool shouldExit = false;

    // Quick Sim Race results popup
    bool showQuickSimResult = false;
    std::vector<QuickRaceResult> quickSimResults;
    std::string quickSimTrackName;
};

static void renderTeamSelectScreen(AppState& app) {
    // Top Title Banner
    ImGui::BeginChild("TeamSelectHeader", ImVec2(0, 78), true,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::BeginGroup();
    ImGui::SetWindowFontScale(1.35f);
    ImGui::TextColored(ImVec4(0.94f, 0.15f, 0.15f, 1.0f), "FORMULA 1 TEAM MANAGEMENT SIMULATOR");
    ImGui::SetWindowFontScale(1.0f);
    ImGui::TextDisabled("11 Constructors  |  10-Race Calendar  |  Cost Cap $215.0M  |  3-Tier Engine & Junior Academy");
    ImGui::EndGroup();
    ImGui::SameLine(ImGui::GetWindowWidth() - 135.0f);
    ImGui::SetCursorPosY((78.0f - 36.0f) * 0.5f);
    if (accentButton("Exit Game", ImVec2(115, 36))) {
        app.shouldExit = true;
    }
    ImGui::EndChild();

    ImGui::Spacing();
    if (app.selectedTeamIdx >= teams.size()) app.selectedTeamIdx = 0;

    ImGui::Columns(2, "TeamSelectSplit", false);
    ImGui::SetColumnWidth(0, ImGui::GetWindowWidth() * 0.52f);

    // Left Column: 11 Constructor Cards (fits cleanly without scrolling)
    ImGui::Text("SELECT A CONSTRUCTOR (%zu TEAMS)", teams.size());
    ImGui::Spacing();

    float availH = ImGui::GetContentRegionAvail().y;
    float gapY = 5.0f;
    float rowH = std::clamp((availH - gapY * (static_cast<float>(teams.size()) - 1.0f) - 6.0f) / static_cast<float>(teams.size()), 42.0f, 54.0f);

    for (size_t i = 0; i < teams.size(); ++i) {
        const TeamData& t = teams[i];
        TeamRating r = calculateTeamOVR(t);
        ImVec4 col = getTeamColor(t.name);
        bool isSelected = (app.selectedTeamIdx == i);

        ImGui::PushID(static_cast<int>(i));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, isSelected ? ImVec4(0.14f, 0.18f, 0.26f, 1.0f) : ImVec4(0.08f, 0.10f, 0.14f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Border, isSelected ? col : ImVec4(0.18f, 0.22f, 0.30f, 1.0f));
        ImGui::BeginChild("TeamRowCard", ImVec2(0, rowH), true,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

        // Left team color bar
        {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImVec2 pMin = ImGui::GetWindowPos();
            ImVec2 pMax = ImVec2(pMin.x + 5.0f, pMin.y + ImGui::GetWindowSize().y);
            dl->AddRectFilled(pMin, pMax, ImGui::ColorConvertFloat4ToU32(col), 8.0f, ImDrawFlags_RoundCornersLeft);
        }

        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 8.0f);
        ImGui::BeginGroup();
        ImGui::TextColored(col, "%s", t.name.c_str());
        ImGui::SameLine(145.0f);
        ImGui::TextDisabled("%s / %s", t.driver1.name.c_str(), t.driver2.name.c_str());
        ImGui::EndGroup();

        ImGui::SameLine(ImGui::GetWindowWidth() - 150.0f);
        ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.18f, 1.0f), "OVR %d", r.ovr);
        ImGui::SameLine(ImGui::GetWindowWidth() - 78.0f);
        if (isSelected) {
            ImGui::TextColored(col, "VIEWING");
        } else {
            ImGui::TextDisabled("Select");
        }

        // Make entire card clickable
        ImGui::SetCursorPos(ImVec2(0, 0));
        if (ImGui::InvisibleButton("##SelectTeamBtn", ImGui::GetWindowSize())) {
            app.selectedTeamIdx = i;
        }
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) {
            app.playerIdx = i;
            app.screen = AppScreen::Dashboard;
            app.rndLogs.clear();
            app.academyLogs.clear();
            app.transferLogs.clear();
            app.hasRaceSession = false;
            app.rndLogs.push_back("Took charge of " + t.name + " (OVR " + std::to_string(r.ovr) + ").");
        }

        ImGui::EndChild();
        ImGui::PopStyleColor(2);
        ImGui::PopID();
        if (i + 1 < teams.size()) {
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() - ImGui::GetStyle().ItemSpacing.y + gapY);
        }
    }

    // Right Column: Team Scouting & Garage Preview
    ImGui::NextColumn();
    const TeamData& sel = teams[app.selectedTeamIdx];
    TeamRating sr = calculateTeamOVR(sel);
    ImVec4 selCol = getTeamColor(sel.name);

    ImGui::Text("CONSTRUCTOR SCOUTING REPORT");
    ImGui::Spacing();

    ImGui::BeginChild("TeamPreviewPanel", ImVec2(0, 0), true,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    // Top team color accent bar
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 pMin = ImGui::GetWindowPos();
        ImVec2 pMax = ImVec2(pMin.x + ImGui::GetWindowSize().x, pMin.y + 5.0f);
        dl->AddRectFilled(pMin, pMax, ImGui::ColorConvertFloat4ToU32(selCol), 8.0f, ImDrawFlags_RoundCornersTop);
    }

    ImGui::Spacing();
    ImGui::SetWindowFontScale(1.55f);
    ImGui::TextColored(selCol, "%s", sel.name.c_str());
    ImGui::SetWindowFontScale(1.0f);
    ImGui::SameLine();
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 6.0f);
    ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.18f, 1.0f), "  |  OVR %d", sr.ovr);
    ImGui::SameLine();
    ImGui::TextColored(sr.synergy > 0 ? ImVec4(0.30f, 0.90f, 0.45f, 1.0f)
                       : (sr.synergy < 0 ? ImVec4(0.95f, 0.35f, 0.35f, 1.0f) : ImVec4(0.75f, 0.75f, 0.75f, 1.0f)),
                       " (Syn %+d)", sr.synergy);
    ImGui::Separator();
    ImGui::Spacing();

    // 4 Pillar Progress Bars
    auto drawPillarBar = [&](const char* label, double val, const ImVec4& barCol) {
        ImGui::Text("%-4s  %.1f", label, val);
        ImGui::SameLine(105.0f);
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, barCol);
        ImGui::ProgressBar(static_cast<float>(val / 100.0), ImVec2(-1, 14), "");
        ImGui::PopStyleColor();
    };
    drawPillarBar("FIN", sr.fin, ImVec4(0.25f, 0.72f, 0.95f, 1.0f));
    drawPillarBar("CAR", sr.car, selCol);
    drawPillarBar("DRV", sr.drv, ImVec4(0.95f, 0.65f, 0.20f, 1.0f));
    drawPillarBar("OPS", sr.ops, ImVec4(0.35f, 0.85f, 0.50f, 1.0f));

    ImGui::Spacing();
    ImGui::TextDisabled("Car Specs: AERO %d | PACE %d | DEV %d | REL %d | STRAT %d | PIT %d",
                        sel.aero, sel.pace, sel.dev, sel.rel, sel.strat, sel.pit);
    ImGui::Text("R&D Budget Room: $%.1fM   |   Crash Reserve: $%.1fM",
                sel.budgetRemainingM, sel.crashReserveM);
    ImGui::Separator();
    ImGui::Spacing();

    // Main Driver Lineup (2 side-by-side mini cards)
    ImGui::Text("MAIN DRIVER LINEUP");
    ImGui::Columns(2, "ScoutDrivers", false);
    auto drawScoutDriver = [](const char* seat, const DriverStats& d) {
        ImGui::BeginChild(seat, ImVec2(0, 88), true,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::Text("%s: %s", seat, d.name.c_str());
        ImGui::TextDisabled("Age %d  |  Salary $%.1fM", d.age, d.salaryM);
        ImGui::Text("Q %d  •  R %d  •  C %d", d.qual, d.race, d.cons);
        ImGui::TextDisabled("POT %d  |  CMP %d", d.pot, d.composure);
        ImGui::EndChild();
    };
    drawScoutDriver("Seat 1", sel.driver1);
    ImGui::NextColumn();
    drawScoutDriver("Seat 2", sel.driver2);
    ImGui::Columns(1);

    ImGui::Spacing();
    ImGui::Text("JUNIOR ACADEMY (%zu PROSPECTS)", sel.academy.size());
    for (const auto& j : sel.academy) {
        ImGui::TextDisabled("• %s (%s, Age %d) — Q/R/C %d/%d/%d | POT %d",
                            j.name.c_str(), stageToString(j.stage).c_str(), j.age,
                            j.qual, j.race, j.cons, j.pot);
    }

    // Bottom CTA button anchored to bottom of preview panel
    float btnH = 48.0f;
    float bottomY = ImGui::GetWindowHeight() - btnH - ImGui::GetStyle().WindowPadding.y;
    if (ImGui::GetCursorPosY() < bottomY) {
        ImGui::SetCursorPosY(bottomY);
    }
    std::string cta = "TAKE CONTROL OF " + sel.name;
    if (accentButton(cta.c_str(), ImVec2(-1, btnH))) {
        app.playerIdx = app.selectedTeamIdx;
        app.screen = AppScreen::Dashboard;
        app.rndLogs.clear();
        app.academyLogs.clear();
        app.hasRaceSession = false;
        app.rndLogs.push_back("Took charge of " + sel.name + " (OVR " + std::to_string(sr.ovr) + ").");
    }

    ImGui::EndChild();
    ImGui::Columns(1);
}

static void renderRnDTab(AppState& app, TeamData& player, const TeamRating& r) {
    ImGui::Columns(2, "RnDCols", true);
    ImGui::SetColumnWidth(0, ImGui::GetWindowWidth() * 0.68f);

    double successPct = std::clamp(0.45 + (player.dev - 70) * 0.012 + (player.inf - 70) * 0.006, 0.35, 0.94) * 100.0;
    ImGui::Text("Cost Cap Room: $%.1fM / $%.1fM   |   Crash Reserve: $%.1fM",
                player.budgetRemainingM, COST_CAP_MILLIONS, player.crashReserveM);
    ImGui::ProgressBar(static_cast<float>(player.budgetRemainingM / COST_CAP_MILLIONS), ImVec2(-1, 14), "");
    ImGui::Spacing();

    ImGui::Text("Car & Facilities:  AERO %d  |  PACE %d  |  DEV %d  |  REL %d  |  INF %d  |  Est. R&D Success: %.0f%%",
                player.aero, player.pace, player.dev, player.rel, player.inf, successPct);
    ImGui::TextDisabled("FIN %.1f  |  CAR %.1f  |  DRV %.1f  |  OPS %.1f  |  OVR %d (%+d Syn)",
                        r.fin, r.car, r.drv, r.ops, r.ovr, r.synergy);
    ImGui::Separator();

    struct CardDef { const char* title; const char* desc; UpgradeFocus focus; float cost; };
    CardDef cards[] = {
        {"Small Aero Package ($4.5M)",   "+1 AERO (safe incremental floor/wing tweak)", UpgradeFocus::AeroSmall, 4.5f},
        {"Major Aero Package ($9.0M)",   "+2/+3 AERO (slow-corner imbalance risk if DEV low)", UpgradeFocus::AeroMajor, 9.0f},
        {"Powertrain / Pace ($6.5M)",    "+1/+2 PACE (ERS mapping & engine drivability)", UpgradeFocus::PaceEngine, 6.5f},
        {"Reliability Patch ($5.0M)",    "+1/+2 REL (gearbox & PU durability)", UpgradeFocus::Reliability, 5.0f},
        {"Wind Tunnel & CFD ($7.5M)",    "+2 DEV (boosts future R&D correlation)", UpgradeFocus::DevFacility, 7.5f},
        {"Crash Repair Reserve ($4.0M)", "+$4.0M reserve buffer for incidents", UpgradeFocus::CrashReserve, 4.0f},
    };

    ImVec2 avail = ImGui::GetContentRegionAvail();
    const float gapX = 14.0f;
    const float gapY = 12.0f;
    const float cardW = std::min(380.0f, (avail.x - gapX - 16.0f) * 0.5f);
    const float cardH = std::min(108.0f, (avail.y - gapY * 2.0f - 16.0f) / 3.0f);
    const float gridW = cardW * 2.0f + gapX;
    const float gridH = cardH * 3.0f + gapY * 2.0f;
    const float startX = ImGui::GetCursorPosX() + std::max(0.0f, (avail.x - gridW) * 0.5f);
    const float startY = ImGui::GetCursorPosY() + std::max(8.0f, (avail.y - gridH) * 0.45f);

    for (int i = 0; i < 6; ++i) {
        int row = i / 2;
        int col = i % 2;
        ImGui::SetCursorPos(ImVec2(startX + col * (cardW + gapX), startY + row * (cardH + gapY)));
        ImGui::PushID(i);
        ImGui::BeginChild("Card", ImVec2(cardW, cardH), true,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::Text("%s", cards[i].title);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("%s", cards[i].desc);
        ImGui::PopStyleColor();

        // Anchor Develop button cleanly at the bottom of the card
        float btnH = 30.0f;
        float bottomY = cardH - btnH - ImGui::GetStyle().WindowPadding.y * 0.6f;
        if (ImGui::GetCursorPosY() < bottomY) {
            ImGui::SetCursorPosY(bottomY);
        }
        bool canAfford = player.budgetRemainingM >= cards[i].cost;
        if (!canAfford) ImGui::BeginDisabled();
        if (accentButton("Develop", ImVec2(-1, btnH))) {
            app.rndLogs.insert(app.rndLogs.begin(), applyRnDUpgrade(player, cards[i].focus, app.rng));
        }
        if (!canAfford) ImGui::EndDisabled();
        ImGui::EndChild();
        ImGui::PopID();
    }

    ImGui::NextColumn();
    ImGui::Text("R&D Engineering Log");
    ImGui::Separator();
    ImGui::BeginChild("RnDLogBox", ImVec2(0, 0), true);
    for (const auto& line : app.rndLogs) {
        ImGui::TextWrapped("- %s", line.c_str());
    }
    ImGui::EndChild();
    ImGui::Columns(1);
}

static void renderDriverCard(const char* seatLabel, const DriverStats& d) {
    ImGui::BeginChild(seatLabel, ImVec2(0, 128), true,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::Text("%s: %s  (Age %d | %s)", seatLabel, d.name.c_str(), d.age,
                d.isVeteran() ? "Veteran" : (d.isRookieOrJunior() ? "Rookie/Junior" : "Prime"));
    int retirePct = getRetirementRiskPct(d.age);
    if (retirePct > 0) {
        ImGui::SameLine();
        ImGui::TextColored(retirePct >= 50 ? ImVec4(0.95f, 0.30f, 0.25f, 1.0f) : ImVec4(0.95f, 0.72f, 0.20f, 1.0f),
                           " [Retire Risk: %d%%]", retirePct);
    }
    ImGui::Separator();
    ImGui::Text("QUAL: %d   RACE: %d   CONS: %d (Eff: %d)   COMPOSURE: %d",
                d.qual, d.race, d.cons, d.effectiveCons(), d.composure);
    ImGui::Text("POT: %d   LEARN: %d   BACKING: %d   Salary: $%.1fM   Contract: %dY   Traj: %s",
                d.pot, d.learn, d.backing, d.salaryM, d.contractYears, trajectoryToString(d.trajectory).c_str());
    if (d.rookieNerves > 0) {
        ImGui::TextColored(ImVec4(0.95f, 0.72f, 0.20f, 1.0f),
                           "Rookie Debut Penalty: -%d CONS (fades with race experience)", d.rookieNerves);
    } else if (retirePct > 0) {
        ImGui::TextDisabled("Tip: Prepare an Academy successor or Scout a replacement before retirement.");
    }
    ImGui::EndChild();
}

static void renderAcademyTab(AppState& app, TeamData& player) {
    ImGui::Columns(2, "MainDriversCols", false);
    renderDriverCard("Seat #1", player.driver1);
    ImGui::NextColumn();
    renderDriverCard("Seat #2", player.driver2);
    ImGui::Columns(1);

    if (hasVeteranRookiePairing(player)) {
        ImGui::TextColored(ImVec4(0.25f, 0.90f, 0.55f, 1.0f),
                           "[MENTORSHIP SYNERGY ACTIVE] Veteran + Rookie pairing gives +%.2f setup bonus & steadier points!",
                           getMentorshipSetupBonus(player));
    } else {
        ImGui::TextDisabled("Tip: Pair a Veteran (Age >= 29) with a Rookie (Age <= 22) to unlock Mentorship Setup Synergy.");
    }

    ImGui::Spacing();

    float logH = 96.0f;
    float midH = std::max(210.0f, ImGui::GetContentRegionAvail().y - logH - 12.0f);

    ImGui::Columns(2, "AcademyAndScoutCols", true);
    ImGui::SetColumnWidth(0, ImGui::GetWindowWidth() * 0.58f);

    // Left: Junior Academy
    ImGui::Text("JUNIOR ACADEMY & PIPELINE (%zu / %d)", player.academy.size(), MAX_ACADEMY_SIZE);
    if (ImGui::BeginTable("AcademyTable", 8,
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp,
        ImVec2(0, midH - 26.0f))) {
        ImGui::TableSetupColumn("Prospect", ImGuiTableColumnFlags_WidthFixed, 110);
        ImGui::TableSetupColumn("Stg", ImGuiTableColumnFlags_WidthFixed, 54);
        ImGui::TableSetupColumn("Age", ImGuiTableColumnFlags_WidthFixed, 34);
        ImGui::TableSetupColumn("Q/R/C", ImGuiTableColumnFlags_WidthFixed, 72);
        ImGui::TableSetupColumn("POT", ImGuiTableColumnFlags_WidthFixed, 38);
        ImGui::TableSetupColumn("LRN", ImGuiTableColumnFlags_WidthFixed, 38);
        ImGui::TableSetupColumn("Traj", ImGuiTableColumnFlags_WidthFixed, 70);
        ImGui::TableSetupColumn("Actions", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();

        for (size_t i = 0; i < player.academy.size(); ++i) {
            const DriverStats& j = player.academy[i];
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0); ImGui::Text("%s", j.name.c_str());
            ImGui::TableSetColumnIndex(1); ImGui::Text("%s", stageToString(j.stage).c_str());
            ImGui::TableSetColumnIndex(2); ImGui::Text("%d", j.age);
            ImGui::TableSetColumnIndex(3); ImGui::Text("%d/%d/%d", j.qual, j.race, j.cons);
            ImGui::TableSetColumnIndex(4); ImGui::Text("%d", j.pot);
            ImGui::TableSetColumnIndex(5); ImGui::Text("%d", j.learn);
            ImGui::TableSetColumnIndex(6);
            ImGui::TextColored(j.trajectory == CareerTrajectory::Breakout ? ImVec4(0.30f, 0.90f, 0.45f, 1.0f)
                               : (j.trajectory == CareerTrajectory::Bust ? ImVec4(0.95f, 0.35f, 0.35f, 1.0f) : ImVec4(0.8f, 0.8f, 0.8f, 1.0f)),
                               "%s", trajectoryToString(j.trajectory).c_str());
            ImGui::TableSetColumnIndex(7);
            ImGui::PushID(static_cast<int>(i));
            bool fp1Disabled = player.fp1UsedThisRace;
            if (fp1Disabled) ImGui::BeginDisabled();
            if (ImGui::Button("FP1")) {
                app.academyLogs.insert(app.academyLogs.begin(), runFP1Session(player, i, app.rng));
            }
            if (fp1Disabled) ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("S1")) {
                app.academyLogs.insert(app.academyLogs.begin(), promoteJuniorToSeat(player, i, 1));
                ImGui::PopID();
                break;
            }
            ImGui::SameLine();
            if (ImGui::Button("S2")) {
                app.academyLogs.insert(app.academyLogs.begin(), promoteJuniorToSeat(player, i, 2));
                ImGui::PopID();
                break;
            }
            ImGui::SameLine();
            if (ImGui::Button("Drop")) {
                app.academyLogs.insert(app.academyLogs.begin(), releaseAcademyJunior(player, i));
                ImGui::PopID();
                break;
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    // Right: Scouting Department (Tuyển Trạch Viên)
    ImGui::NextColumn();
    ImGui::Text("SCOUTS (Lv.%d/%d)", player.scoutLevel, MAX_SCOUT_LEVEL);
    ImGui::SameLine();
    bool maxScout = (player.scoutLevel >= MAX_SCOUT_LEVEL);
    if (maxScout) ImGui::BeginDisabled();
    if (ImGui::Button(maxScout ? "Max" : "Up ($3.0M)")) {
        app.academyLogs.insert(app.academyLogs.begin(), upgradeScoutNetwork(player));
    }
    if (maxScout) ImGui::EndDisabled();
    ImGui::SameLine();
    bool scoutDisabled = player.scoutedThisRace;
    if (scoutDisabled) ImGui::BeginDisabled();
    if (accentButton(scoutDisabled ? "Scouted" : "Find ($0.5M)")) {
        app.academyLogs.insert(app.academyLogs.begin(), runScoutingMission(player, app.rng));
    }
    if (scoutDisabled) ImGui::EndDisabled();

    if (ImGui::BeginTable("ScoutPoolTable", 7,
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp,
        ImVec2(0, midH - 26.0f))) {
        ImGui::TableSetupColumn("Prospect", ImGuiTableColumnFlags_WidthFixed, 110);
        ImGui::TableSetupColumn("Stg", ImGuiTableColumnFlags_WidthFixed, 38);
        ImGui::TableSetupColumn("Age", ImGuiTableColumnFlags_WidthFixed, 34);
        ImGui::TableSetupColumn("Q/R/C", ImGuiTableColumnFlags_WidthFixed, 72);
        ImGui::TableSetupColumn("POT", ImGuiTableColumnFlags_WidthFixed, 38);
        ImGui::TableSetupColumn("Fee", ImGuiTableColumnFlags_WidthFixed, 50);
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();

        for (size_t i = 0; i < player.scoutPool.size(); ++i) {
            const DriverStats& sp = player.scoutPool[i];
            double fee = calcScoutingFeeM(sp);
            bool isWonder = (sp.pot >= 91);

            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            if (isWonder) ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.18f, 1.0f), "%s*", sp.name.c_str());
            else ImGui::Text("%s", sp.name.c_str());
            ImGui::TableSetColumnIndex(1); ImGui::Text("%s", stageToString(sp.stage).c_str());
            ImGui::TableSetColumnIndex(2); ImGui::Text("%d", sp.age);
            ImGui::TableSetColumnIndex(3); ImGui::Text("%d/%d/%d", sp.qual, sp.race, sp.cons);
            ImGui::TableSetColumnIndex(4);
            ImGui::TextColored(isWonder ? ImVec4(0.30f, 0.90f, 0.45f, 1.0f) : ImVec4(0.85f, 0.85f, 0.85f, 1.0f), "%d", sp.pot);
            ImGui::TableSetColumnIndex(5); ImGui::Text("$%.1fM", fee);
            ImGui::TableSetColumnIndex(6);
            ImGui::PushID(static_cast<int>(1000 + i));
            bool canSign = (static_cast<int>(player.academy.size()) < MAX_ACADEMY_SIZE) && (player.budgetRemainingM >= fee);
            if (!canSign) ImGui::BeginDisabled();
            if (accentButton("Sign", ImVec2(-1, 0))) {
                app.academyLogs.insert(app.academyLogs.begin(), signScoutedProspect(player, i));
                ImGui::PopID();
                break;
            }
            if (!canSign) ImGui::EndDisabled();
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::Columns(1);

    ImGui::Spacing();
    ImGui::BeginChild("AcademyLog", ImVec2(0, -1), true);
    for (const auto& log : app.academyLogs) {
        ImGui::TextWrapped("- %s", log.c_str());
    }
    ImGui::EndChild();
}

static void completeRaceAndAdvance(AppState& app) {
    app.hasRaceSession = false;
    app.raceAutoPlaying = false;
    app.raceIdx++;
    if (app.raceIdx >= calendar.size()) {
        app.seasonSummary = runEndOfSeasonSummary(teams, app.season, app.rng);
        app.showEndOfSeason = true;
        app.screen = AppScreen::EndOfSeason;
    }
}

static void renderRaceTab(AppState& app, TeamData& player, const Track& nextTrack, double dt) {
    if (!app.hasRaceSession) {
        ImGui::BeginChild("PreWeekendBox", ImVec2(0, 220), true);
        ImGui::Text("Next Grand Prix: Round %zu/%zu - %s", app.raceIdx + 1, calendar.size(), nextTrack.name.c_str());
        ImGui::Separator();
        ImGui::Text("Circuit Laps: %d  |  Aero Importance: %.0f%%  |  Tire Wear: %.2fx  |  Rain Chance: %.0f%%",
                    nextTrack.laps, nextTrack.aeroWeight * 100.0, nextTrack.tireWearRate, nextTrack.rainChance * 100.0);
        ImGui::Text("Weekend Setup Bonus: +%.2f  (FP1 + Mentorship)",
                    player.setupBonus + getMentorshipSetupBonus(player));
        ImGui::Spacing();
        if (accentButton("Start Qualifying (Q1 / Q2 / Q3)", ImVec2(280, 44))) {
            simulateAIRacePrep(teams, app.playerIdx, app.rng);
            app.raceSession = initRaceSession(teams, app.playerIdx, nextTrack, app.rng);
            app.hasRaceSession = true;
            app.startTire1 = app.raceSession.raining ? 3 : 1;
            app.startTire2 = app.raceSession.raining ? 3 : 1;
            app.raceAutoPlaying = false;
        }
        ImGui::SameLine();
        if (ImGui::Button("Quick Sim Race (OVR)", ImVec2(220, 44))) {
            simulateAIRacePrep(teams, app.playerIdx, app.rng);
            app.quickSimResults = quickSimRace(teams, nextTrack, app.rng);
            app.quickSimTrackName = nextTrack.name;
            app.showQuickSimResult = true;
        }
        ImGui::EndChild();

        // Quick Sim Race results popup
        if (app.showQuickSimResult) {
            ImGui::OpenPopup("QuickSimResults");
            app.showQuickSimResult = false;
        }
        if (ImGui::BeginPopupModal("QuickSimResults", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.18f, 1.0f), "QUICK SIM RACE RESULTS - %s", app.quickSimTrackName.c_str());
            ImGui::Separator();
            ImGui::Spacing();

            if (ImGui::BeginTable("QuickSimTable", 5,
                ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(540, 420))) {
                ImGui::TableSetupColumn("Pos", ImGuiTableColumnFlags_WidthFixed, 45);
                ImGui::TableSetupColumn("Driver", ImGuiTableColumnFlags_WidthFixed, 125);
                ImGui::TableSetupColumn("Team", ImGuiTableColumnFlags_WidthFixed, 125);
                ImGui::TableSetupColumn("Points", ImGuiTableColumnFlags_WidthFixed, 60);
                ImGui::TableSetupColumn("Status", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableHeadersRow();

                static constexpr int qPts[10] = {25, 18, 15, 12, 10, 8, 6, 4, 2, 1};
                for (size_t i = 0; i < app.quickSimResults.size(); ++i) {
                    const auto& qr = app.quickSimResults[i];
                    bool isPlayer = (qr.teamIdx == app.playerIdx);
                    ImGui::TableNextRow();
                    if (isPlayer) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, IM_COL32(95, 25, 25, 115));
                    ImGui::TableSetColumnIndex(0);
                    if (qr.dnf) ImGui::TextDisabled("DNF");
                    else ImGui::Text("P%d", qr.position);
                    ImGui::TableSetColumnIndex(1); ImGui::Text("%s", qr.driverName.c_str());
                    ImGui::TableSetColumnIndex(2); ImGui::TextColored(getTeamColor(qr.teamName), "%s", qr.teamName.c_str());
                    ImGui::TableSetColumnIndex(3);
                    if (!qr.dnf && i < 10) ImGui::Text("+%d", qPts[i]);
                    else ImGui::TextDisabled("-");
                    ImGui::TableSetColumnIndex(4);
                    if (qr.dnf) ImGui::TextColored(ImVec4(0.9f, 0.3f, 0.3f, 1.0f), "%s", qr.dnfReason.c_str());
                    else if (i == 0) ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.18f, 1.0f), "WINNER");
                    else if (i < 3) ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.5f, 1.0f), "Podium");
                    else if (i < 10) ImGui::Text("Points");
                    else ImGui::TextDisabled("Finished");
                }
                ImGui::EndTable();
            }

            ImGui::Spacing();
            if (accentButton("Continue", ImVec2(180, 38))) {
                completeRaceAndAdvance(app);
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Close (keep results)", ImVec2(200, 38))) {
                completeRaceAndAdvance(app);
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        return;
    }

    RaceSession& s = app.raceSession;

    // Auto-play tick (~3 laps/sec)
    if (s.started && !s.finished && app.raceAutoPlaying) {
        app.autoPlayTimer += dt;
        if (app.autoPlayTimer >= 0.30) {
            app.autoPlayTimer = 0.0;
            stepRaceOneLap(s, teams, app.rng);
            if (s.finished || s.safetyCar) {
                if (s.finished) app.raceAutoPlaying = false;
            }
        }
    }

    // PRE-RACE: Qualifying Results + Starting Tire Setup
    if (!s.started) {
        ImGui::Columns(2, "QualiCols", true);
        ImGui::SetColumnWidth(0, ImGui::GetWindowWidth() * 0.62f);

        ImGui::Text("QUALIFYING RESULTS: %s %s", s.track.name.c_str(), s.qualiWet ? "[WET]" : "[DRY]");
        if (ImGui::BeginTable("QualiTable", 5,
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(0, 440))) {
            ImGui::TableSetupColumn("Grid", ImGuiTableColumnFlags_WidthFixed, 48);
            ImGui::TableSetupColumn("Session", ImGuiTableColumnFlags_WidthFixed, 58);
            ImGui::TableSetupColumn("Driver", ImGuiTableColumnFlags_WidthFixed, 130);
            ImGui::TableSetupColumn("Team", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("Best Lap / Gap", ImGuiTableColumnFlags_WidthFixed, 160);
            ImGui::TableHeadersRow();

            int totalCars = static_cast<int>(s.qualiGrid.size());
            int q2Cut = std::max(totalCars - 6, totalCars * 3 / 4);
            int q3Cut = std::max(q2Cut - 6, 10);
            double poleLap = s.qualiGrid.empty() ? 0.0 : s.qualiGrid[0].qualiBestLapSec;

            for (int i = 0; i < totalCars; ++i) {
                const auto& c = s.qualiGrid[i];
                bool isPlayer = (c.teamIdx == app.playerIdx);
                const char* seg = (i < q3Cut) ? "Q3" : ((i < q2Cut) ? "Q2 out" : "Q1 out");

                ImGui::TableNextRow();
                if (isPlayer) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, IM_COL32(90, 25, 25, 110));
                ImGui::TableSetColumnIndex(0); ImGui::Text("P%d", c.gridPos);
                ImGui::TableSetColumnIndex(1); ImGui::TextDisabled("%s", seg);
                ImGui::TableSetColumnIndex(2); ImGui::Text("%s", c.driverName.c_str());
                ImGui::TableSetColumnIndex(3); ImGui::TextColored(getTeamColor(c.teamName), "%s", c.teamName.c_str());
                ImGui::TableSetColumnIndex(4);
                std::string lap = formatLapTimeStr(c.qualiBestLapSec);
                if (i == 0) ImGui::TextColored(ImVec4(0.85f, 0.35f, 0.95f, 1.0f), "%s [POLE]", lap.c_str());
                else if (i < q3Cut) ImGui::Text("%s (+%dms)", lap.c_str(), static_cast<int>((c.qualiBestLapSec - poleLap) * 1000));
                else ImGui::Text("%s", lap.c_str());
            }
            ImGui::EndTable();
        }

        ImGui::NextColumn();
        ImGui::BeginChild("RacePrepBox", ImVec2(0, 440), true);
        ImGui::Text("Pre-Race Strategy");
        ImGui::Separator();
        const char* tireItems[] = {"Soft (Fast, High Wear)", "Medium (Balanced)", "Hard (Durable)", "Intermediate (Wet)"};
        ImGui::Text("%s Starting Tire:", player.driver1.name.c_str());
        ImGui::Combo("##StartT1", &app.startTire1, tireItems, 4);
        ImGui::Text("%s Starting Tire:", player.driver2.name.c_str());
        ImGui::Combo("##StartT2", &app.startTire2, tireItems, 4);
        ImGui::Spacing();
        ImGui::Checkbox("Auto-Manage Strategy (use Team STRAT)", &s.autoManagePlayer);
        ImGui::Spacing();
        auto idxToCompound = [](int idx) {
            if (idx == 0) return TireCompound::Soft;
            if (idx == 2) return TireCompound::Hard;
            if (idx == 3) return TireCompound::Inter;
            return TireCompound::Medium;
        };
        if (accentButton("LIGHTS OUT & AWAY WE GO!", ImVec2(-1, 48))) {
            beginRaceLightsOut(s, idxToCompound(app.startTire1), idxToCompound(app.startTire2));
        }
        ImGui::EndChild();
        ImGui::Columns(1);
        return;
    }

    // LIVE RACE / POST-RACE PIT WALL
    ImGui::Text("LAP %d / %d", s.currentLap, s.track.laps);
    ImGui::SameLine();
    ImGui::TextColored(s.raining ? ImVec4(0.3f, 0.7f, 1.0f, 1.0f) : ImVec4(0.95f, 0.8f, 0.3f, 1.0f),
                       s.raining ? "  [RAIN]" : "  [DRY]");
    if (s.safetyCar) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.0f, 1.0f), "  [SAFETY CAR DEPLOYED]");
    }
    if (s.finished) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.3f, 0.95f, 0.45f, 1.0f), "  [CHECKERED FLAG]");
    }
    ImGui::ProgressBar(static_cast<float>(s.currentLap) / static_cast<float>(s.track.laps), ImVec2(-1, 12), "");

    ImGui::Columns(2, "LiveRaceCols", true);
    ImGui::SetColumnWidth(0, ImGui::GetWindowWidth() * 0.62f);

    if (ImGui::BeginTable("TimingTower", 7,
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(0, 430))) {
        ImGui::TableSetupColumn("Pos", ImGuiTableColumnFlags_WidthFixed, 40);
        ImGui::TableSetupColumn("Driver", ImGuiTableColumnFlags_WidthFixed, 115);
        ImGui::TableSetupColumn("Team", ImGuiTableColumnFlags_WidthFixed, 110);
        ImGui::TableSetupColumn("Gap", ImGuiTableColumnFlags_WidthFixed, 80);
        ImGui::TableSetupColumn("Tire", ImGuiTableColumnFlags_WidthFixed, 45);
        ImGui::TableSetupColumn("Tire Life", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Pits", ImGuiTableColumnFlags_WidthFixed, 40);
        ImGui::TableHeadersRow();

        double leaderTime = 0.0;
        for (const auto& c : s.cars) {
            if (!c.dnf) { leaderTime = c.totalTimeSec; break; }
        }

        for (size_t i = 0; i < s.cars.size(); ++i) {
            const auto& c = s.cars[i];
            bool isPlayer = (c.teamIdx == app.playerIdx);
            ImGui::TableNextRow();
            if (isPlayer) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, IM_COL32(95, 25, 25, 115));

            ImGui::TableSetColumnIndex(0); ImGui::Text("P%zu", i + 1);
            ImGui::TableSetColumnIndex(1); ImGui::Text("%s", c.driverName.c_str());
            ImGui::TableSetColumnIndex(2); ImGui::TextColored(getTeamColor(c.teamName), "%s", c.teamName.c_str());
            ImGui::TableSetColumnIndex(3);
            if (c.dnf) ImGui::TextColored(ImVec4(0.9f, 0.3f, 0.3f, 1.0f), "DNF (%s)", c.dnfReason.c_str());
            else if (i == 0) ImGui::Text("Leader");
            else ImGui::Text("+%.1fs", c.totalTimeSec - leaderTime);

            ImGui::TableSetColumnIndex(4);
            ImGui::TextColored(getTireColor(c.tire), "[%s]", tireName(c.tire).c_str());

            ImGui::TableSetColumnIndex(5);
            float life = static_cast<float>(std::clamp(100.0 - c.tireWear, 0.0, 100.0)) / 100.0f;
            ImGui::ProgressBar(life, ImVec2(-1, 14));

            ImGui::TableSetColumnIndex(6);
            ImGui::Text("%d", c.pitStops);
        }
        ImGui::EndTable();
    }

    ImGui::NextColumn();
    ImGui::BeginChild("PitWallControls", ImVec2(0, 430), true);
    if (!s.finished) {
        ImGui::Text("Simulation Controls");
        if (ImGui::Button("+1 Lap")) stepRaceOneLap(s, teams, app.rng);
        ImGui::SameLine();
        if (ImGui::Button("+5 Laps")) {
            for (int k = 0; k < 5 && !s.finished; ++k) stepRaceOneLap(s, teams, app.rng);
        }
        ImGui::SameLine();
        if (accentButton(app.raceAutoPlaying ? "Pause" : "Play Auto")) {
            app.raceAutoPlaying = !app.raceAutoPlaying;
        }
        ImGui::SameLine();
        if (ImGui::Button("Sim Finish")) {
            while (!s.finished) stepRaceOneLap(s, teams, app.rng);
            app.raceAutoPlaying = false;
        }
        ImGui::Checkbox("Auto-Manage Player STRAT", &s.autoManagePlayer);
        ImGui::Separator();

        // Find player cars in current order
        for (int seat = 1; seat <= 2; ++seat) {
            for (auto& c : s.cars) {
                if (c.teamIdx == app.playerIdx && c.seat == seat) {
                    ImGui::PushID(seat);
                    ImGui::Text("%s  |  %s", c.driverName.c_str(), c.dnf ? "OUT" : "Running");
                    if (!c.dnf && !s.autoManagePlayer) {
                        if (ImGui::RadioButton("Push", c.mode == PaceMode::Push)) c.mode = PaceMode::Push;
                        ImGui::SameLine();
                        if (ImGui::RadioButton("Manage", c.mode == PaceMode::Manage)) c.mode = PaceMode::Manage;
                        ImGui::SameLine();
                        if (ImGui::RadioButton("Save", c.mode == PaceMode::Save)) c.mode = PaceMode::Save;

                        if (ImGui::Button("Pit->S")) { performPitStop(c, TireCompound::Soft, app.rng); s.eventLog.push_back("[Lap " + std::to_string(s.currentLap) + "] Manual Pit: " + c.driverName + " -> S"); }
                        ImGui::SameLine();
                        if (ImGui::Button("Pit->M")) { performPitStop(c, TireCompound::Medium, app.rng); s.eventLog.push_back("[Lap " + std::to_string(s.currentLap) + "] Manual Pit: " + c.driverName + " -> M"); }
                        ImGui::SameLine();
                        if (ImGui::Button("Pit->H")) { performPitStop(c, TireCompound::Hard, app.rng); s.eventLog.push_back("[Lap " + std::to_string(s.currentLap) + "] Manual Pit: " + c.driverName + " -> H"); }
                        ImGui::SameLine();
                        if (ImGui::Button("Pit->I")) { performPitStop(c, TireCompound::Inter, app.rng); s.eventLog.push_back("[Lap " + std::to_string(s.currentLap) + "] Manual Pit: " + c.driverName + " -> I"); }
                    }
                    ImGui::Separator();
                    ImGui::PopID();
                }
            }
        }
    } else {
        if (accentButton("Complete Weekend & Continue", ImVec2(-1, 44))) {
            completeRaceAndAdvance(app);
            ImGui::EndChild();
            ImGui::Columns(1);
            return;
        }
        ImGui::Separator();
    }

    ImGui::Text("Race Control Feed");
    ImGui::BeginChild("RaceFeed", ImVec2(0, 0), true);
    for (auto it = s.eventLog.rbegin(); it != s.eventLog.rend(); ++it) {
        ImGui::TextWrapped("%s", it->c_str());
    }
    ImGui::EndChild();
    ImGui::EndChild();
    ImGui::Columns(1);
}

static void renderTransferMarketTab(AppState& app, TeamData& player) {
    // Top: Current Lineup Contracts & Offer Terms
    ImGui::Columns(3, "TransferTopCols", false);
    ImGui::SetColumnWidth(0, ImGui::GetWindowWidth() * 0.34f);
    ImGui::SetColumnWidth(1, ImGui::GetWindowWidth() * 0.34f);

    auto drawContractCard = [&](int seatNum, const DriverStats& d) {
        ImGui::PushID(seatNum);
        ImGui::BeginChild("ContractCard", ImVec2(0, 100), true,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        int ovr = static_cast<int>(std::lround(calcDriverIndividual(d)));
        ImGui::Text("Seat #%d: %s  (OVR %d | Age %d)", seatNum, d.name.c_str(), ovr, d.age);
        ImVec4 ctrCol = (d.contractYears <= 0) ? ImVec4(0.95f, 0.25f, 0.25f, 1.0f)
                      : (d.contractYears == 1 ? ImVec4(0.95f, 0.78f, 0.18f, 1.0f) : ImVec4(0.35f, 0.90f, 0.50f, 1.0f));
        ImGui::TextColored(ctrCol, "Contract: %d yr%s", d.contractYears, d.contractYears == 1 ? "" : "s");
        ImGui::SameLine();
        ImGui::TextDisabled(" | Sal $%.1fM | Val $%.1fM", d.salaryM, calcDriverMarketValueM(d));

        double renFee = calcRenewalFeeM(d);
        bool canRenew = (d.contractYears < 5) && (player.budgetRemainingM >= renFee);
        if (!canRenew) ImGui::BeginDisabled();
        char btnLbl[48];
        std::snprintf(btnLbl, sizeof(btnLbl), "Renew +2Y ($%.1fM)", renFee);
        if (ImGui::Button(btnLbl, ImVec2(-1, 28))) {
            app.transferLogs.insert(app.transferLogs.begin(), renewDriverContract(player, seatNum, 2));
        }
        if (!canRenew) ImGui::EndDisabled();
        ImGui::EndChild();
        ImGui::PopID();
    };

    drawContractCard(1, player.driver1);
    ImGui::NextColumn();
    drawContractCard(2, player.driver2);
    ImGui::NextColumn();

    ImGui::BeginChild("TransferTerms", ImVec2(0, 100), true,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::Text("REPLACE SEAT & TERMS");

    auto seatToggleBtn = [&](const char* label, int seatVal, float w) {
        bool active = (app.transferTargetSeat == seatVal);
        if (active) {
            if (accentButton(label, ImVec2(w, 26))) app.transferTargetSeat = seatVal;
        } else {
            if (ImGui::Button(label, ImVec2(w, 26))) app.transferTargetSeat = seatVal;
        }
    };
    float halfW = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    seatToggleBtn("Seat #1", 1, halfW);
    ImGui::SameLine();
    seatToggleBtn("Seat #2", 2, halfW);

    ImGui::Text("Length:");
    ImGui::SameLine();
    if (ImGui::RadioButton("1Y", app.transferContractYears == 1)) app.transferContractYears = 1;
    ImGui::SameLine();
    if (ImGui::RadioButton("2Y", app.transferContractYears == 2)) app.transferContractYears = 2;
    ImGui::SameLine();
    if (ImGui::RadioButton("3Y", app.transferContractYears == 3)) app.transferContractYears = 3;
    ImGui::SameLine();
    ImGui::Checkbox("+20%", &app.transferSalaryBoost);
    ImGui::EndChild();
    ImGui::Columns(1);

    ImGui::Spacing();

    float logH = 92.0f;
    float midH = std::max(210.0f, ImGui::GetContentRegionAvail().y - logH - 12.0f);

    ImGui::Columns(2, "TransferMarketSplit", true);
    ImGui::SetColumnWidth(0, ImGui::GetWindowWidth() * 0.43f);

    // Left: Free Agents Pool
    ImGui::Text("FREE AGENTS MARKET (%zu AVAILABLE)", freeAgents.size());
    if (ImGui::BeginTable("FreeAgentsTable", 7,
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp,
        ImVec2(0, midH - 26.0f))) {
        ImGui::TableSetupColumn("Driver", ImGuiTableColumnFlags_WidthFixed, 108);
        ImGui::TableSetupColumn("Age", ImGuiTableColumnFlags_WidthFixed, 34);
        ImGui::TableSetupColumn("OVR", ImGuiTableColumnFlags_WidthFixed, 38);
        ImGui::TableSetupColumn("POT", ImGuiTableColumnFlags_WidthFixed, 38);
        ImGui::TableSetupColumn("Sal", ImGuiTableColumnFlags_WidthFixed, 48);
        ImGui::TableSetupColumn("Fee", ImGuiTableColumnFlags_WidthFixed, 48);
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();

        for (size_t i = 0; i < freeAgents.size(); ++i) {
            const DriverStats& fa = freeAgents[i];
            int ovr = static_cast<int>(std::lround(calcDriverIndividual(fa)));
            double fee = calcFreeAgentSignFeeM(fa) + (app.transferSalaryBoost ? 1.0 : 0.0);
            const DriverStats& curSeat = (app.transferTargetSeat == 1) ? player.driver1 : player.driver2;
            double newSal = std::round((fa.salaryM * (app.transferSalaryBoost ? 1.15 : 1.0)) * 10.0) / 10.0;
            double upfront = fee + std::max(0.0, newSal - curSeat.salaryM) * 0.5;

            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0); ImGui::Text("%s", fa.name.c_str());
            ImGui::TableSetColumnIndex(1); ImGui::Text("%d", fa.age);
            ImGui::TableSetColumnIndex(2); ImGui::Text("%d", ovr);
            ImGui::TableSetColumnIndex(3); ImGui::Text("%d", fa.pot);
            ImGui::TableSetColumnIndex(4); ImGui::Text("$%.1fM", newSal);
            ImGui::TableSetColumnIndex(5); ImGui::Text("$%.1fM", upfront);
            ImGui::TableSetColumnIndex(6);
            ImGui::PushID(static_cast<int>(2000 + i));
            bool canAfford = player.budgetRemainingM >= upfront;
            if (!canAfford) ImGui::BeginDisabled();
            if (accentButton("Sign", ImVec2(-1, 0))) {
                app.transferLogs.insert(app.transferLogs.begin(),
                    signFreeAgentToSeat(player, i, app.transferTargetSeat, app.transferContractYears, app.transferSalaryBoost));
                ImGui::PopID();
                break;
            }
            if (!canAfford) ImGui::EndDisabled();
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    // Right: Rival Drivers (Buyout / Poaching)
    ImGui::NextColumn();
    ImGui::Text("RIVAL DRIVERS (BUYOUT & POACHING)");
    ImGui::SameLine(ImGui::GetColumnWidth() - 210.0f);
    ImGui::SetNextItemWidth(190.0f);
    ImGui::InputTextWithHint("##TransferFilter", "Filter driver / team...", app.transferSearchBuf, sizeof(app.transferSearchBuf));

    auto containsCI = [](const std::string& hay, const char* needle) {
        if (!needle || needle[0] == '\0') return true;
        std::string h = hay, n = needle;
        for (char& c : h) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        for (char& c : n) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return h.find(n) != std::string::npos;
    };

    if (ImGui::BeginTable("RivalDriversTable", 8,
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp,
        ImVec2(0, midH - 26.0f))) {
        ImGui::TableSetupColumn("Driver", ImGuiTableColumnFlags_WidthFixed, 102);
        ImGui::TableSetupColumn("Team", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Age", ImGuiTableColumnFlags_WidthFixed, 32);
        ImGui::TableSetupColumn("OVR", ImGuiTableColumnFlags_WidthFixed, 36);
        ImGui::TableSetupColumn("Ctr", ImGuiTableColumnFlags_WidthFixed, 34);
        ImGui::TableSetupColumn("Buyout", ImGuiTableColumnFlags_WidthFixed, 56);
        ImGui::TableSetupColumn("Int%", ImGuiTableColumnFlags_WidthFixed, 42);
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed, 68);
        ImGui::TableHeadersRow();

        bool transferDone = false;
        for (size_t ti = 0; ti < teams.size() && !transferDone; ++ti) {
            if (ti == app.playerIdx) continue;
            const TeamData& rival = teams[ti];
            for (int seat = 1; seat <= 2 && !transferDone; ++seat) {
                const DriverStats& rd = (seat == 1) ? rival.driver1 : rival.driver2;
                if (!containsCI(rd.name, app.transferSearchBuf) && !containsCI(rival.name, app.transferSearchBuf)) {
                    continue;
                }
                int ovr = static_cast<int>(std::lround(calcDriverIndividual(rd)));
                double buyout = calcContractBuyoutM(rd);
                const DriverStats& buyerCur = (app.transferTargetSeat == 1) ? player.driver1 : player.driver2;
                double newSal = std::round((rd.salaryM * (app.transferSalaryBoost ? 1.20 : 1.05)) * 10.0) / 10.0;
                double totalCost = buyout + std::max(0.0, newSal - buyerCur.salaryM) * 0.5;
                int interest = calcTransferInterestPct(player, rival, rd, app.transferSalaryBoost);

                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0); ImGui::Text("%s", rd.name.c_str());
                ImGui::TableSetColumnIndex(1); ImGui::TextColored(getTeamColor(rival.name), "%s", rival.name.c_str());
                ImGui::TableSetColumnIndex(2); ImGui::Text("%d", rd.age);
                ImGui::TableSetColumnIndex(3); ImGui::Text("%d", ovr);
                ImGui::TableSetColumnIndex(4); ImGui::Text("%dY", rd.contractYears);
                ImGui::TableSetColumnIndex(5); ImGui::Text("$%.1fM", totalCost);
                ImGui::TableSetColumnIndex(6);
                ImGui::TextColored(interest >= 70 ? ImVec4(0.30f, 0.90f, 0.45f, 1.0f)
                                   : (interest >= 45 ? ImVec4(0.95f, 0.78f, 0.18f, 1.0f) : ImVec4(0.95f, 0.35f, 0.35f, 1.0f)),
                                   "%d%%", interest);
                ImGui::TableSetColumnIndex(7);
                ImGui::PushID(static_cast<int>(3000 + ti * 2 + seat));
                bool canAfford = player.budgetRemainingM >= totalCost;
                if (!canAfford) ImGui::BeginDisabled();
                if (ImGui::Button("Buyout", ImVec2(-1, 0))) {
                    app.transferLogs.insert(app.transferLogs.begin(),
                        poachRivalDriver(teams, app.playerIdx, ti, seat, app.transferTargetSeat,
                                         app.transferContractYears, app.transferSalaryBoost, app.rng));
                    transferDone = true;
                }
                if (!canAfford) ImGui::EndDisabled();
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }
    ImGui::Columns(1);

    ImGui::Spacing();
    ImGui::BeginChild("TransferLogBox", ImVec2(0, -1), true);
    for (const auto& log : app.transferLogs) {
        ImGui::TextWrapped("- %s", log.c_str());
    }
    ImGui::EndChild();
}

static void renderStandingsTab(const AppState& app) {
    std::vector<size_t> order(teams.size());
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [](size_t a, size_t b) {
        if (teams[a].constructorPoints != teams[b].constructorPoints)
            return teams[a].constructorPoints > teams[b].constructorPoints;
        return calculateTeamOVR(teams[a]).ovr > calculateTeamOVR(teams[b]).ovr;
    });

    struct DrvRow { std::string name; std::string team; size_t teamIdx; int pts; int ovr; };
    std::vector<DrvRow> drvRows;
    drvRows.reserve(teams.size() * 2);
    for (size_t idx = 0; idx < teams.size(); ++idx) {
        const auto& t = teams[idx];
        drvRows.push_back({t.driver1.name, t.name, idx, t.driver1Points, static_cast<int>(std::lround(calcDriverIndividual(t.driver1)))});
        drvRows.push_back({t.driver2.name, t.name, idx, t.driver2Points, static_cast<int>(std::lround(calcDriverIndividual(t.driver2)))});
    }
    std::sort(drvRows.begin(), drvRows.end(), [](const DrvRow& a, const DrvRow& b) {
        if (a.pts != b.pts) return a.pts > b.pts;
        return a.ovr > b.ovr;
    });

    auto medalColor = [](int place) -> ImVec4 {
        if (place == 1) return ImVec4(0.98f, 0.82f, 0.20f, 1.0f);
        if (place == 2) return ImVec4(0.80f, 0.84f, 0.90f, 1.0f);
        if (place == 3) return ImVec4(0.84f, 0.54f, 0.28f, 1.0f);
        return ImVec4(0.85f, 0.85f, 0.88f, 1.0f);
    };

    // Top Leaders Summary Strip (2 cards)
    int topConsPts = order.empty() ? 0 : teams[order[0]].constructorPoints;
    int topDrvPts  = drvRows.empty() ? 0 : drvRows[0].pts;

    ImGui::Columns(2, "StandingsLeaders", false);
    if (!order.empty()) {
        const TeamData& leadTeam = teams[order[0]];
        ImVec4 leadCol = getTeamColor(leadTeam.name);
        int playerPos = 1;
        for (size_t i = 0; i < order.size(); ++i) {
            if (order[i] == app.playerIdx) { playerPos = static_cast<int>(i + 1); break; }
        }
        ImGui::BeginChild("ConsLeaderCard", ImVec2(0, 58), true,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::TextDisabled("CONSTRUCTORS' LEADER");
        ImGui::SameLine(ImGui::GetWindowWidth() - 165.0f);
        ImGui::TextDisabled("Your Team: P%d (%d pts)", playerPos, teams[app.playerIdx].constructorPoints);
        ImGui::SetWindowFontScale(1.18f);
        ImGui::TextColored(leadCol, "P1 %s", leadTeam.name.c_str());
        ImGui::SetWindowFontScale(1.0f);
        ImGui::SameLine();
        ImGui::Text("  —  %d pts  (OVR %d)", leadTeam.constructorPoints, calculateTeamOVR(leadTeam).ovr);
        ImGui::EndChild();
    }
    ImGui::NextColumn();
    if (!drvRows.empty()) {
        const DrvRow& leadDrv = drvRows[0];
        ImVec4 leadCol = getTeamColor(leadDrv.team);
        ImGui::BeginChild("DrvLeaderCard", ImVec2(0, 58), true,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::TextDisabled("DRIVERS' LEADER");
        ImGui::SameLine(ImGui::GetWindowWidth() - 155.0f);
        ImGui::TextDisabled("Season %d • Round %zu/%zu", app.season, app.raceIdx + 1, calendar.size());
        ImGui::SetWindowFontScale(1.18f);
        ImGui::Text("P1 %s", leadDrv.name.c_str());
        ImGui::SetWindowFontScale(1.0f);
        ImGui::SameLine();
        ImGui::TextColored(leadCol, " (%s)", leadDrv.team.c_str());
        ImGui::SameLine();
        ImGui::Text("  —  %d pts  (OVR %d)", leadDrv.pts, leadDrv.ovr);
        ImGui::EndChild();
    }
    ImGui::Columns(1);
    ImGui::Spacing();

    // Main Split Tables
    ImGui::Columns(2, "StandingsCols", true);
    ImGui::SetColumnWidth(0, ImGui::GetWindowWidth() * 0.54f);

    ImGui::Text("CONSTRUCTORS' CHAMPIONSHIP");
    if (ImGui::BeginTable("ConsStandings", 6,
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp,
        ImVec2(0, -1))) {
        ImGui::TableSetupColumn("Pos", ImGuiTableColumnFlags_WidthFixed, 42);
        ImGui::TableSetupColumn("Team", ImGuiTableColumnFlags_WidthFixed, 125);
        ImGui::TableSetupColumn("Lineup", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("OVR", ImGuiTableColumnFlags_WidthFixed, 45);
        ImGui::TableSetupColumn("Gap", ImGuiTableColumnFlags_WidthFixed, 56);
        ImGui::TableSetupColumn("Pts", ImGuiTableColumnFlags_WidthFixed, 95);
        ImGui::TableHeadersRow();

        for (size_t i = 0; i < order.size(); ++i) {
            const TeamData& t = teams[order[i]];
            ImVec4 tCol = getTeamColor(t.name);
            int place = static_cast<int>(i + 1);
            int gap = t.constructorPoints - topConsPts;
            float ratio = (topConsPts > 0) ? static_cast<float>(t.constructorPoints) / static_cast<float>(topConsPts) : 0.0f;

            ImGui::TableNextRow();
            if (order[i] == app.playerIdx) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, IM_COL32(95, 25, 25, 115));
            ImGui::TableSetColumnIndex(0); ImGui::TextColored(medalColor(place), "P%d", place);
            ImGui::TableSetColumnIndex(1); ImGui::TextColored(tCol, "%s", t.name.c_str());
            ImGui::TableSetColumnIndex(2); ImGui::TextDisabled("%s / %s", t.driver1.name.c_str(), t.driver2.name.c_str());
            ImGui::TableSetColumnIndex(3); ImGui::Text("%d", calculateTeamOVR(t).ovr);
            ImGui::TableSetColumnIndex(4);
            if (i == 0) ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.18f, 1.0f), "Lead");
            else ImGui::TextDisabled("%d", gap);
            ImGui::TableSetColumnIndex(5);
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, tCol);
            char ptsBuf[16];
            std::snprintf(ptsBuf, sizeof(ptsBuf), "%d", t.constructorPoints);
            ImGui::ProgressBar(ratio, ImVec2(-1, 16), ptsBuf);
            ImGui::PopStyleColor();
        }
        ImGui::EndTable();
    }

    ImGui::NextColumn();
    ImGui::Text("DRIVERS' CHAMPIONSHIP");
    if (ImGui::BeginTable("DrvStandings", 6,
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp,
        ImVec2(0, -1))) {
        ImGui::TableSetupColumn("Pos", ImGuiTableColumnFlags_WidthFixed, 42);
        ImGui::TableSetupColumn("Driver", ImGuiTableColumnFlags_WidthFixed, 115);
        ImGui::TableSetupColumn("Team", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("OVR", ImGuiTableColumnFlags_WidthFixed, 44);
        ImGui::TableSetupColumn("Gap", ImGuiTableColumnFlags_WidthFixed, 54);
        ImGui::TableSetupColumn("Pts", ImGuiTableColumnFlags_WidthFixed, 52);
        ImGui::TableHeadersRow();

        for (size_t i = 0; i < drvRows.size(); ++i) {
            const auto& dr = drvRows[i];
            int place = static_cast<int>(i + 1);
            int gap = dr.pts - topDrvPts;
            ImGui::TableNextRow();
            if (dr.teamIdx == app.playerIdx) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, IM_COL32(95, 25, 25, 115));
            ImGui::TableSetColumnIndex(0); ImGui::TextColored(medalColor(place), "P%d", place);
            ImGui::TableSetColumnIndex(1); ImGui::Text("%s", dr.name.c_str());
            ImGui::TableSetColumnIndex(2); ImGui::TextColored(getTeamColor(dr.team), "%s", dr.team.c_str());
            ImGui::TableSetColumnIndex(3); ImGui::Text("%d", dr.ovr);
            ImGui::TableSetColumnIndex(4);
            if (i == 0) ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.18f, 1.0f), "Lead");
            else ImGui::TextDisabled("%d", gap);
            ImGui::TableSetColumnIndex(5); ImGui::Text("%d", dr.pts);
        }
        ImGui::EndTable();
    }
    ImGui::Columns(1);
}

static void renderEndOfSeasonScreen(AppState& app) {
    const SeasonSummary& sum = app.seasonSummary;
    const std::string& playerTeam = teams[app.playerIdx].name;

    // Top Summary Header
    ImGui::BeginChild("SeasonEndHeader", ImVec2(0, 62), true,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::SetWindowFontScale(1.30f);
    ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.18f, 1.0f), "END OF SEASON %d - CHAMPIONSHIP SUMMARY", sum.seasonNumber);
    ImGui::SetWindowFontScale(1.0f);
    if (sum.regReset) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.95f, 0.25f, 0.25f, 1.0f), "  [FIA REGULATION RESET APPLIED!]");
    }
    ImGui::SameLine(ImGui::GetWindowWidth() - 520.0f);
    if (accentButton(("Start Season " + std::to_string(sum.seasonNumber + 1)).c_str(), ImVec2(190, 36))) {
        app.season += 1;
        app.raceIdx = 0;
        app.showEndOfSeason = false;
        app.screen = AppScreen::Dashboard;
        ImGui::EndChild();
        return;
    }
    ImGui::SameLine();
    if (ImGui::Button("Switch Team", ImVec2(140, 36))) {
        loadData();
        app.season = 1;
        app.raceIdx = 0;
        app.hasRaceSession = false;
        app.showEndOfSeason = false;
        app.screen = AppScreen::TeamSelect;
        ImGui::EndChild();
        return;
    }
    ImGui::SameLine();
    if (ImGui::Button("Exit Game", ImVec2(140, 36))) {
        app.shouldExit = true;
        ImGui::EndChild();
        return;
    }
    ImGui::EndChild();

    ImGui::Spacing();

    // Champions Banner (2 cards side by side)
    ImGui::Columns(2, "ChampionsRow", false);
    if (!sum.rows.empty()) {
        const auto& wc = sum.rows[0];
        ImVec4 wcCol = getTeamColor(wc.teamName);
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.95f, 0.78f, 0.18f, 0.85f));
        ImGui::BeginChild("WCCCard", ImVec2(0, 64), true,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.18f, 1.0f), "CONSTRUCTORS' WORLD CHAMPION");
        ImGui::SetWindowFontScale(1.25f);
        ImGui::TextColored(wcCol, "%s", wc.teamName.c_str());
        ImGui::SetWindowFontScale(1.0f);
        ImGui::SameLine();
        ImGui::Text("  —  %d pts  (Next OVR %d)", wc.points, wc.ovrAfter);
        ImGui::EndChild();
        ImGui::PopStyleColor();
    }
    ImGui::NextColumn();
    if (!sum.driverRows.empty()) {
        const auto& wd = sum.driverRows[0];
        ImVec4 wdCol = getTeamColor(wd.teamName);
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.95f, 0.78f, 0.18f, 0.85f));
        ImGui::BeginChild("WDCCard", ImVec2(0, 64), true,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.18f, 1.0f), "DRIVERS' WORLD CHAMPION");
        ImGui::SetWindowFontScale(1.25f);
        ImGui::Text("%s", wd.driverName.c_str());
        ImGui::SetWindowFontScale(1.0f);
        ImGui::SameLine();
        ImGui::TextColored(wdCol, " (%s)", wd.teamName.c_str());
        ImGui::SameLine();
        ImGui::Text("  —  %d pts  (OVR %d)", wd.points, wd.ovr);
        ImGui::EndChild();
        ImGui::PopStyleColor();
    }
    ImGui::Columns(1);

    ImGui::Spacing();

    // Two-column tables: Constructors' Standings + Drivers' Championship
    auto medalColor = [](int place) -> ImVec4 {
        if (place == 1) return ImVec4(0.98f, 0.82f, 0.20f, 1.0f);
        if (place == 2) return ImVec4(0.80f, 0.84f, 0.90f, 1.0f);
        if (place == 3) return ImVec4(0.84f, 0.54f, 0.28f, 1.0f);
        return ImVec4(0.85f, 0.85f, 0.88f, 1.0f);
    };

    float tablesH = sum.transferNotes.empty() ? -1.0f : std::max(260.0f, ImGui::GetContentRegionAvail().y - 115.0f);

    ImGui::Columns(2, "EndSeasonTables", true);
    ImGui::SetColumnWidth(0, ImGui::GetWindowWidth() * 0.58f);

    ImGui::Text("CONSTRUCTORS' CHAMPIONSHIP & PIPELINE");
    if (ImGui::BeginTable("SeasonSumTable", 5,
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp,
        ImVec2(0, tablesH))) {
        ImGui::TableSetupColumn("Pos", ImGuiTableColumnFlags_WidthFixed, 42);
        ImGui::TableSetupColumn("Team", ImGuiTableColumnFlags_WidthFixed, 120);
        ImGui::TableSetupColumn("Pts", ImGuiTableColumnFlags_WidthFixed, 52);
        ImGui::TableSetupColumn("OVR", ImGuiTableColumnFlags_WidthFixed, 48);
        ImGui::TableSetupColumn("BUD & Driver Pipeline", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();

        for (const auto& row : sum.rows) {
            bool isPlayer = (row.teamName == playerTeam);
            ImGui::TableNextRow();
            if (isPlayer) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, IM_COL32(95, 25, 25, 115));
            ImGui::TableSetColumnIndex(0); ImGui::TextColored(medalColor(row.place), "P%d", row.place);
            ImGui::TableSetColumnIndex(1); ImGui::TextColored(getTeamColor(row.teamName), "%s", row.teamName.c_str());
            ImGui::TableSetColumnIndex(2); ImGui::Text("%d", row.points);
            ImGui::TableSetColumnIndex(3); ImGui::Text("%d", row.ovrAfter);
            ImGui::TableSetColumnIndex(4);
            std::string summary = "BUD " + std::string(row.budDelta >= 0 ? "+" : "") + std::to_string(row.budDelta);
            for (const auto& n : row.pipelineNotes) summary += "  |  " + n;
            ImGui::TextWrapped("%s", summary.c_str());
        }
        ImGui::EndTable();
    }

    ImGui::NextColumn();
    ImGui::Text("DRIVERS' CHAMPIONSHIP");
    if (ImGui::BeginTable("SeasonDriverTable", 5,
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp,
        ImVec2(0, tablesH))) {
        ImGui::TableSetupColumn("Pos", ImGuiTableColumnFlags_WidthFixed, 42);
        ImGui::TableSetupColumn("Driver", ImGuiTableColumnFlags_WidthFixed, 120);
        ImGui::TableSetupColumn("Team", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("OVR", ImGuiTableColumnFlags_WidthFixed, 48);
        ImGui::TableSetupColumn("Pts", ImGuiTableColumnFlags_WidthFixed, 52);
        ImGui::TableHeadersRow();

        for (const auto& dr : sum.driverRows) {
            bool isPlayer = (dr.teamName == playerTeam);
            ImGui::TableNextRow();
            if (isPlayer) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, IM_COL32(95, 25, 25, 115));
            ImGui::TableSetColumnIndex(0); ImGui::TextColored(medalColor(dr.place), "P%d", dr.place);
            ImGui::TableSetColumnIndex(1); ImGui::Text("%s", dr.driverName.c_str());
            ImGui::TableSetColumnIndex(2); ImGui::TextColored(getTeamColor(dr.teamName), "%s", dr.teamName.c_str());
            ImGui::TableSetColumnIndex(3); ImGui::Text("%d", dr.ovr);
            ImGui::TableSetColumnIndex(4); ImGui::Text("%d", dr.points);
        }
        ImGui::EndTable();
    }
    ImGui::Columns(1);

    if (!sum.transferNotes.empty()) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.35f, 0.85f, 0.95f, 1.0f), "SILLY SEASON TRANSFER WIRE");
        ImGui::BeginChild("SillySeasonWire", ImVec2(0, -1), true);
        for (const auto& tn : sum.transferNotes) {
            ImGui::TextWrapped("• %s", tn.c_str());
        }
        ImGui::EndChild();
    }
}

static void renderDashboardScreen(AppState& app, double dt) {
    TeamData& player = teams[app.playerIdx];
    TeamRating r = calculateTeamOVR(player);
    const Track& nextTrack = calendar[app.raceIdx];
    ImVec4 teamCol = getTeamColor(player.name);

    // Header bar (F1 Pit Wall telemetry banner)
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.10f, 0.14f, 1.0f));
    ImGui::BeginChild("HeaderBar", ImVec2(0, 88), true,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    // Left vertical team color accent strip
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 pMin = ImGui::GetWindowPos();
        ImVec2 pMax = ImVec2(pMin.x + 6.0f, pMin.y + ImGui::GetWindowSize().y);
        dl->AddRectFilled(pMin, pMax, ImGui::ColorConvertFloat4ToU32(teamCol), 8.0f, ImDrawFlags_RoundCornersLeft);
    }

    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 8.0f);
    if (ImGui::BeginTable("HeaderLayout", 3, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("TeamInfo", ImGuiTableColumnFlags_WidthFixed, 340.0f);
        ImGui::TableSetupColumn("Telemetry", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Actions", ImGuiTableColumnFlags_WidthFixed, 360.0f);
        ImGui::TableNextRow();

        // Column 1: Team Name + OVR Badge + Drivers
        ImGui::TableSetColumnIndex(0);
        ImGui::SetWindowFontScale(1.30f);
        ImGui::TextColored(teamCol, "%s", player.name.c_str());
        ImGui::SetWindowFontScale(1.0f);
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.18f, 1.0f), " [OVR %d]", r.ovr);
        ImGui::TextDisabled("%s  •  %s  |  Pts: %d",
                            player.driver1.name.c_str(), player.driver2.name.c_str(), player.constructorPoints);

        // Column 2: Pillars + Season/Round/Finance
        ImGui::TableSetColumnIndex(1);
        ImGui::Text("FIN %.0f   CAR %.0f   DRV %.0f   OPS %.0f   ", r.fin, r.car, r.drv, r.ops);
        ImGui::SameLine();
        ImGui::TextColored(r.synergy > 0 ? ImVec4(0.30f, 0.90f, 0.45f, 1.0f)
                           : (r.synergy < 0 ? ImVec4(0.95f, 0.35f, 0.35f, 1.0f) : ImVec4(0.75f, 0.75f, 0.75f, 1.0f)),
                           "SYN %+d", r.synergy);
        ImGui::Text("S%d R%zu/%zu: %s (%dL)  |  Cap $%.1fM  |  Res $%.1fM  |  Setup +%.2f",
                    app.season, app.raceIdx + 1, calendar.size(), nextTrack.name.c_str(), nextTrack.laps,
                    player.budgetRemainingM, player.crashReserveM,
                    player.setupBonus + getMentorshipSetupBonus(player));

        // Column 3: Right-aligned Action Buttons
        ImGui::TableSetColumnIndex(2);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 10.0f);
        if (ImGui::Button("Sim Season", ImVec2(112, 34))) {
            app.hasRaceSession = false;
            app.raceAutoPlaying = false;
            while (app.raceIdx < calendar.size()) {
                simulateAIRacePrep(teams, app.playerIdx, app.rng);
                quickSimRace(teams, calendar[app.raceIdx], app.rng);
                app.raceIdx++;
            }
            app.seasonSummary = runEndOfSeasonSummary(teams, app.season, app.rng);
            app.screen = AppScreen::EndOfSeason;
            ImGui::EndTable();
            ImGui::EndChild();
            ImGui::PopStyleColor();
            ImGui::PopStyleVar();
            return;
        }
        ImGui::SameLine();
        if (ImGui::Button("Switch Team", ImVec2(114, 34))) {
            loadData();
            app.season = 1;
            app.raceIdx = 0;
            app.hasRaceSession = false;
            app.screen = AppScreen::TeamSelect;
            ImGui::EndTable();
            ImGui::EndChild();
            ImGui::PopStyleColor();
            ImGui::PopStyleVar();
            return;
        }
        ImGui::SameLine();
        if (accentButton("Exit", ImVec2(96, 34))) {
            app.shouldExit = true;
            ImGui::EndTable();
            ImGui::EndChild();
            ImGui::PopStyleColor();
            ImGui::PopStyleVar();
            return;
        }

        ImGui::EndTable();
    }

    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();

    ImGui::Spacing();
    if (ImGui::BeginTabBar("MainTabs")) {
        if (ImGui::BeginTabItem("Tier 1: R&D & Cost Cap")) {
            renderRnDTab(app, player, r);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Junior Academy & Drivers")) {
            renderAcademyTab(app, player);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Transfer Market")) {
            renderTransferMarketTab(app, player);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Tier 2: Race Weekend")) {
            renderRaceTab(app, player, nextTrack, dt);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Championship Standings")) {
            renderStandingsTab(app);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int) {
    loadData();
    AppState app;

    WNDCLASSEXW wc = {
        sizeof(wc), CS_CLASSDC, WndProc, 0L, 0L, hInstance,
        nullptr, nullptr, nullptr, nullptr, L"F1SimClass", nullptr
    };
    RegisterClassExW(&wc);
    HWND hwnd = CreateWindowW(
        wc.lpszClassName, L"Formula 1 Team Management Simulator",
        WS_OVERLAPPEDWINDOW, 80, 60, 1280, 800,
        nullptr, nullptr, wc.hInstance, nullptr);

    if (!CreateDeviceD3D(hwnd)) {
        CleanupDeviceD3D();
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        return 1;
    }

    ShowWindow(hwnd, SW_SHOWDEFAULT);
    UpdateWindow(hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr; // Don't clutter workspace with imgui.ini

    if (GetFileAttributesW(L"C:\\Windows\\Fonts\\segoeui.ttf") != INVALID_FILE_ATTRIBUTES) {
        io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", 17.0f);
    }

    applyF1DarkTheme();
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);

    const float clearColor[4] = { 0.05f, 0.06f, 0.09f, 1.0f };
    LARGE_INTEGER freq, lastTime;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&lastTime);

    bool done = false;
    while (!done) {
        MSG msg;
        while (PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
            if (msg.message == WM_QUIT) done = true;
        }
        if (done) break;

        if (g_SwapChainOccluded && g_pSwapChain->Present(0, DXGI_PRESENT_TEST) == DXGI_STATUS_OCCLUDED) {
            Sleep(10);
            continue;
        }
        g_SwapChainOccluded = false;

        if (g_ResizeWidth != 0 && g_ResizeHeight != 0) {
            CleanupRenderTarget();
            g_pSwapChain->ResizeBuffers(0, g_ResizeWidth, g_ResizeHeight, DXGI_FORMAT_UNKNOWN, 0);
            g_ResizeWidth = g_ResizeHeight = 0;
            CreateRenderTarget();
        }

        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        double dt = static_cast<double>(now.QuadPart - lastTime.QuadPart) / static_cast<double>(freq.QuadPart);
        lastTime = now;

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        // Full-viewport host window
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->WorkPos);
        ImGui::SetNextWindowSize(vp->WorkSize);
        ImGui::Begin("F1SimRoot", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoBringToFrontOnFocus);

        if (app.screen == AppScreen::TeamSelect) {
            renderTeamSelectScreen(app);
        } else if (app.screen == AppScreen::Dashboard) {
            renderDashboardScreen(app, dt);
        } else {
            renderEndOfSeasonScreen(app);
        }

        ImGui::End();

        if (app.shouldExit) {
            done = true;
        }

        ImGui::Render();
        g_pd3dDeviceContext->OMSetRenderTargets(1, &g_mainRenderTargetView, nullptr);
        g_pd3dDeviceContext->ClearRenderTargetView(g_mainRenderTargetView, clearColor);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        HRESULT hr = g_pSwapChain->Present(1, 0);
        g_SwapChainOccluded = (hr == DXGI_STATUS_OCCLUDED);
    }

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    CleanupDeviceD3D();
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return 0;
}