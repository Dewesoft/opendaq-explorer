#include "app.h"
#include "embedded_assets.h"
#include "format.h"
#include "theme.h"
#include "ui.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <nfd.h>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include <stb_image.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

namespace
{
constexpr float kBaseTextSize = 14.0f;
constexpr float kLargeTextFactor = 1.5f;
constexpr int kMinWidth = 1024;
constexpr int kMinHeight = 640;
constexpr int kDefaultWidth = 1280;
constexpr int kDefaultHeight = 800;

struct Shell
{
    GLFWwindow* window = nullptr;
    App* app = nullptr;
    bool inFrame = false;
    bool fontsDirty = false;
    float rasterDensity = 1.0f;
    double geometryChangedAt = -1.0;
    bool maximized = false;
    int restoreX = 0, restoreY = 0, restoreW = 0, restoreH = 0;
};

Shell gShell;

uint16_t be16(const unsigned char* p)
{
    return static_cast<uint16_t>((p[0] << 8) | p[1]);
}

uint32_t be32(const unsigned char* p)
{
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) | (static_cast<uint32_t>(p[2]) << 8) | p[3];
}

// Dear ImGui sizes a font by its ascent-to-descent height; the specification names the em size.
// The factor comes from the face's own head and hhea tables.
float emToRasterFactor(const unsigned char* ttf, size_t size)
{
    if (size < 12)
        return 1.0f;
    const uint16_t tables = be16(ttf + 4);
    int unitsPerEm = 0, ascent = 0, descent = 0;
    for (uint16_t i = 0; i < tables && 12 + (i + 1) * size_t{16} <= size; ++i)
    {
        const unsigned char* rec = ttf + 12 + i * 16;
        const uint32_t offset = be32(rec + 8);
        if (std::memcmp(rec, "head", 4) == 0 && offset + 20 <= size)
            unitsPerEm = be16(ttf + offset + 18);
        else if (std::memcmp(rec, "hhea", 4) == 0 && offset + 8 <= size)
        {
            ascent = static_cast<int16_t>(be16(ttf + offset + 4));
            descent = static_cast<int16_t>(be16(ttf + offset + 6));
        }
    }
    if (unitsPerEm <= 0 || ascent - descent <= 0)
        return 1.0f;
    return static_cast<float>(ascent - descent) / static_cast<float>(unitsPerEm);
}

void buildFonts()
{
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();
    static ImVector<ImWchar> ranges;
    if (ranges.empty())
    {
        ImFontGlyphRangesBuilder builder;
        builder.AddRanges(io.Fonts->GetGlyphRangesDefault());
        static const ImWchar extra[] = {0x0100, 0x017F, 0x2000, 0x206F, 0x2190, 0x21FF, 0x2200, 0x22FF, 0};
        builder.AddRanges(extra);
        builder.BuildRanges(&ranges);
    }
    const float factor = emToRasterFactor(embedded::font_roboto_medium, sizeof embedded::font_roboto_medium);
    ImFontConfig cfg;
    cfg.FontDataOwnedByAtlas = false;
    cfg.OversampleH = 2;
    cfg.OversampleV = 2;
    cfg.RasterizerDensity = gShell.rasterDensity;
    void* data = const_cast<unsigned char*>(embedded::font_roboto_medium);
    const int dataSize = static_cast<int>(sizeof embedded::font_roboto_medium);
    ImFont* base = io.Fonts->AddFontFromMemoryTTF(data, dataSize, theme::pt(kBaseTextSize) * factor, &cfg, ranges.Data);
    ImFont* large =
        io.Fonts->AddFontFromMemoryTTF(data, dataSize, theme::pt(kBaseTextSize * kLargeTextFactor) * factor, &cfg, ranges.Data);
    io.FontDefault = base;
    ui::setFonts(base, large);
    io.Fonts->Build();
}

void rebuildFonts()
{
    ImGui_ImplOpenGL3_DestroyFontsTexture();
    buildFonts();
    ImGui_ImplOpenGL3_CreateFontsTexture();
}

void setIcon(GLFWwindow* window)
{
    struct Png
    {
        const unsigned char* data;
        size_t size;
    };
    const Png pngs[] = {
        {embedded::icon_16, sizeof embedded::icon_16},   {embedded::icon_24, sizeof embedded::icon_24},
        {embedded::icon_32, sizeof embedded::icon_32},   {embedded::icon_48, sizeof embedded::icon_48},
        {embedded::icon_64, sizeof embedded::icon_64},   {embedded::icon_128, sizeof embedded::icon_128},
        {embedded::icon_256, sizeof embedded::icon_256},
    };
    std::vector<GLFWimage> images;
    std::vector<unsigned char*> pixels;
    for (const Png& p : pngs)
    {
        int w = 0, h = 0, n = 0;
        unsigned char* px = stbi_load_from_memory(p.data, static_cast<int>(p.size), &w, &h, &n, 4);
        if (!px)
            continue;
        pixels.push_back(px);
        images.push_back(GLFWimage{w, h, px});
    }
    if (!images.empty())
        glfwSetWindowIcon(window, static_cast<int>(images.size()), images.data());
    for (unsigned char* px : pixels)
        stbi_image_free(px);
}

// On macOS and Wayland window coordinates are already points, backed by a denser framebuffer.
bool coordinatesArePoints()
{
    const int platform = glfwGetPlatform();
    return platform == GLFW_PLATFORM_COCOA || platform == GLFW_PLATFORM_WAYLAND;
}

void applyContentScale(float scale)
{
    if (scale <= 0.0f)
        scale = 1.0f;
    const bool points = coordinatesArePoints();
    theme::setDpi(points ? 1.0f : scale);
    gShell.rasterDensity = points ? scale : 1.0f;
}

void applyWindowContentScale(GLFWwindow* window)
{
    float sx = 1.0f, sy = 1.0f;
    glfwGetWindowContentScale(window, &sx, &sy);
    applyContentScale(sx);
}

void applySizeLimits(GLFWwindow* window)
{
    const float s = theme::dpi();
    glfwSetWindowSizeLimits(window, static_cast<int>(kMinWidth * s), static_cast<int>(kMinHeight * s), GLFW_DONT_CARE,
                            GLFW_DONT_CARE);
}

void storeGeometry()
{
    Settings& s = gShell.app->settings();
    const float scale = theme::dpi();
    s.setInt("window/x", static_cast<long long>(std::lround(gShell.restoreX / scale)));
    s.setInt("window/y", static_cast<long long>(std::lround(gShell.restoreY / scale)));
    s.setInt("window/width", static_cast<long long>(std::lround(gShell.restoreW / scale)));
    s.setInt("window/height", static_cast<long long>(std::lround(gShell.restoreH / scale)));
    s.setBool("window/maximized", gShell.maximized);
}

void trackRestoreGeometry(GLFWwindow* window)
{
    if (glfwGetWindowAttrib(window, GLFW_MAXIMIZED) || glfwGetWindowAttrib(window, GLFW_ICONIFIED))
        return;
    glfwGetWindowPos(window, &gShell.restoreX, &gShell.restoreY);
    glfwGetWindowSize(window, &gShell.restoreW, &gShell.restoreH);
}

void renderFrame()
{
    if (gShell.inFrame)
        return;
    gShell.inFrame = true;
    if (gShell.fontsDirty)
    {
        gShell.fontsDirty = false;
        rebuildFonts();
    }
    theme::applyStyle();
    gShell.app->beginFrame(glfwGetTime());
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    gShell.app->draw();
    ImGui::Render();
    int fbw = 0, fbh = 0;
    glfwGetFramebufferSize(gShell.window, &fbw, &fbh);
    glViewport(0, 0, fbw, fbh);
    const ImVec4 bg = theme::colorV(Tok::Background);
    glClearColor(bg.x, bg.y, bg.z, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    glfwSwapBuffers(gShell.window);
    gShell.inFrame = false;
}

void wake()
{
    glfwPostEmptyEvent();
}

// A saved position is kept only when it lies on a connected display; positions are stored in
// points of the display they were on, so each display is tried with its own scale.
bool placeOnDisplay(long long px, long long py, int& outX, int& outY)
{
    int count = 0;
    GLFWmonitor** monitors = glfwGetMonitors(&count);
    for (int i = 0; i < count; ++i)
    {
        float sx = 1.0f, sy = 1.0f;
        if (!coordinatesArePoints())
            glfwGetMonitorContentScale(monitors[i], &sx, &sy);
        int mx, my, mw, mh;
        glfwGetMonitorWorkarea(monitors[i], &mx, &my, &mw, &mh);
        const int x = static_cast<int>(std::lround(px * sx));
        const int y = static_cast<int>(std::lround(py * sy));
        const int probeX = x + static_cast<int>(40 * sx);
        const int probeY = y + static_cast<int>(10 * sy);
        if (probeX >= mx && probeX < mx + mw && probeY >= my && probeY < my + mh)
        {
            outX = x;
            outY = y;
            return true;
        }
    }
    return false;
}

std::string gLastGlfwError;

void onGlfwError(int code, const char* text)
{
    std::fprintf(stderr, "GLFW error %d: %s\n", code, text);
    gLastGlfwError = text;
}

// The window, and with it the error dialog, does not exist yet.
int failStartup()
{
#ifdef _WIN32
    const std::string text = "openDAQ Explorer could not open its window.\n\n" + gLastGlfwError;
    MessageBoxA(nullptr, text.c_str(), "openDAQ Explorer", MB_OK | MB_ICONERROR);
#endif
    return 1;
}
}

int main()
{
    glfwSetErrorCallback(onGlfwError);
    if (!glfwInit())
        return failStartup();
    NFD_Init();

    App app(wake);
    gShell.app = &app;

    GLFWmonitor* primary = glfwGetPrimaryMonitor();
    float primaryScale = 1.0f, unused = 1.0f;
    glfwGetMonitorContentScale(primary, &primaryScale, &unused);
    applyContentScale(primaryScale);

    app.start();
    Settings& s = app.settings();
    const int savedW = static_cast<int>(std::max<long long>(kMinWidth, s.getInt("window/width").value_or(kDefaultWidth)));
    const int savedH = static_cast<int>(std::max<long long>(kMinHeight, s.getInt("window/height").value_or(kDefaultHeight)));
    const bool savedMax = s.getBool("window/maximized").value_or(false);

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    GLFWwindow* window = glfwCreateWindow(savedW, savedH, "openDAQ Explorer", nullptr, nullptr);
    if (!window)
    {
        app.shutdown();
        glfwTerminate();
        return failStartup();
    }
    gShell.window = window;
    setIcon(window);

    int posX = 0, posY = 0;
    const auto sx = s.getInt("window/x");
    const auto sy = s.getInt("window/y");
    if (sx && sy && placeOnDisplay(*sx, *sy, posX, posY))
        glfwSetWindowPos(window, posX, posY);
    else
    {
        int mx, my, mw, mh, ww, wh;
        glfwGetMonitorWorkarea(primary, &mx, &my, &mw, &mh);
        glfwGetWindowSize(window, &ww, &wh);
        glfwSetWindowPos(window, mx + (mw - ww) / 2, my + (mh - wh) / 2);
    }
    applyWindowContentScale(window);
    applySizeLimits(window);
    trackRestoreGeometry(window);

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 150");
    buildFonts();
    theme::applyStyle();

    glfwSetWindowContentScaleCallback(window, [](GLFWwindow* w, float scale, float) {
        applyContentScale(scale);
        applySizeLimits(w);
        gShell.fontsDirty = true;
    });
    glfwSetWindowPosCallback(window, [](GLFWwindow* w, int, int) {
        trackRestoreGeometry(w);
        gShell.geometryChangedAt = glfwGetTime();
    });
    glfwSetWindowSizeCallback(window, [](GLFWwindow* w, int, int) {
        trackRestoreGeometry(w);
        gShell.geometryChangedAt = glfwGetTime();
    });
    glfwSetWindowMaximizeCallback(window, [](GLFWwindow*, int maximized) {
        gShell.maximized = maximized != 0;
        storeGeometry();
        gShell.app->saveSettings();
    });
    glfwSetWindowRefreshCallback(window, [](GLFWwindow*) { renderFrame(); });

    glfwShowWindow(window);
    if (savedMax)
        glfwMaximizeWindow(window);
    gShell.maximized = savedMax;

    int settleFrames = 3;
    while (!glfwWindowShouldClose(window))
    {
        const double now = glfwGetTime();
        if (app.wantsContinuousFrames(now) || settleFrames > 0)
            glfwPollEvents();
        else
        {
            double wait = app.nextWakeIn(now);
            if (gShell.geometryChangedAt >= 0.0)
            {
                const double due = std::max(0.0, gShell.geometryChangedAt + 0.5 - now);
                wait = wait < 0.0 ? due : std::min(wait, due);
            }
            if (wait < 0.0)
                glfwWaitEvents();
            else
                glfwWaitEventsTimeout(std::max(wait, 0.001));
            settleFrames = 3;
        }
        if (settleFrames > 0)
            --settleFrames;
        if (gShell.geometryChangedAt >= 0.0 && glfwGetTime() - gShell.geometryChangedAt >= 0.5)
        {
            gShell.geometryChangedAt = -1.0;
            storeGeometry();
            app.saveSettings();
        }
        renderFrame();
        app.runPendingFileDialog();
    }

    storeGeometry();
    glfwHideWindow(window);
    app.shutdown();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    NFD_Quit();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
