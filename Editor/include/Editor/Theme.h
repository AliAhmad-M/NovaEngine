#pragma once
#include <imgui.h>

namespace Nova::Editor::Theme
{
    /**
     * @brief Converts 0-255 RGB(A) values to an ImGui color vector.
     * @param r Red channel in the range [0, 255].
     * @param g Green channel in the range [0, 255].
     * @param b Blue channel in the range [0, 255].
     * @param a Alpha channel in the range [0, 1].
     * @return Color expressed as an ImVec4.
     */
    inline ImVec4 Rgb(int r, int g, int b, float a = 1.0f)
    {
        return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a);
    }

    /**
     * @brief Converts an ImGui color vector to a packed 32-bit color.
     * @param c Source color.
     * @param alphaMul Multiplier applied to the alpha channel.
     * @return Packed ImU32 color value.
     */
    inline ImU32 U32(const ImVec4& c, float alphaMul = 1.0f)
    {
        ImVec4 v = c;
        v.w *= alphaMul;
        return ImGui::ColorConvertFloat4ToU32(v);
    }

    /** @brief Returns the darkest surface color used for recessed UI areas. */
    inline ImVec4 Sunken()      { return Rgb(20, 20, 20); }      // inputs, wells, deep panels
    /** @brief Returns the base window background color. */
    inline ImVec4 Base()        { return Rgb(36, 36, 36); }      // window background
    /** @brief Returns the raised surface color used for cards and popups. */
    inline ImVec4 Raised()      { return Rgb(47, 47, 47); }      // cards, popups, headers
    /** @brief Returns the hover color for raised surfaces. */
    inline ImVec4 RaisedHover() { return Rgb(58, 58, 58); }

    /** @brief Returns the default border color. */
    inline ImVec4 Border()       { return Rgb(58, 58, 58); }
    /** @brief Returns the stronger border color used for emphasis. */
    inline ImVec4 BorderStrong() { return Rgb(82, 82, 82); }

    /** @brief Returns the primary accent color. */
    inline ImVec4 Accent()       { return Rgb(66, 133, 244); }
    /** @brief Returns the hover accent color. */
    inline ImVec4 AccentHover()  { return Rgb(92, 152, 250); }
    /** @brief Returns the active accent color. */
    inline ImVec4 AccentActive() { return Rgb(48, 110, 215); }
    /** @brief Returns a translucent soft accent color. */
    inline ImVec4 AccentSoft()   { return Rgb(66, 133, 244, 0.22f); }
    /** @brief Returns the text color used on top of accent fills. */
    inline ImVec4 OnAccent()     { return Rgb(255, 255, 255); }

    // Contrast: every text color below reaches WCAG AAA (7:1) on the surfaces it
    // is drawn on, including hover states. Accent() stays bright for icons,
    // outlines and checkmarks (WCAG 1.4.11 needs 3:1 there); filled buttons
    // with white text use the darker *Fill colors instead.

    /** @brief Filled accent button behind white text (white: 7.6:1). */
    inline ImVec4 AccentFill()       { return Rgb(41, 82, 151); }
    /** @brief Hovered filled accent button (white: 7.3:1). */
    inline ImVec4 AccentFillHover()  { return Rgb(42, 85, 156); }
    /** @brief Pressed filled accent button (white: 8.8:1). */
    inline ImVec4 AccentFillActive() { return Rgb(36, 73, 134); }
    /** @brief Accent-colored text and icons on dark surfaces (7.4:1 on AccentSoft). */
    inline ImVec4 AccentText()       { return Rgb(180, 208, 255); }

    /** @brief Returns the success button fill (play / build), white text 7.6:1. */
    inline ImVec4 Success()       { return Rgb(34, 95, 55); }
    /** @brief Returns the hover success color. */
    inline ImVec4 SuccessHover()  { return Rgb(35, 99, 57); }
    /** @brief Returns the active success color. */
    inline ImVec4 SuccessActive() { return Rgb(30, 84, 49); }

    /** @brief Log level colors (7.2:1 or more on every console background). */
    inline ImVec4 InfoColor()  { return Rgb(176, 209, 255); }
    inline ImVec4 WarnColor()  { return Rgb(242, 201, 109); }
    inline ImVec4 ErrorColor() { return Rgb(249, 192, 192); }

    /** @brief Danger-colored text on dark surfaces (7.6:1 on popups). */
    inline ImVec4 Danger()       { return Rgb(255, 170, 160); }
    /** @brief Filled danger button behind white text (white: 7.6:1). */
    inline ImVec4 DangerFill()       { return Rgb(131, 64, 59); }
    /** @brief Hovered filled danger button (white: 7.3:1). */
    inline ImVec4 DangerFillHover()  { return Rgb(135, 66, 61); }
    /** @brief Pressed filled danger button (white: 8.7:1). */
    inline ImVec4 DangerFillActive() { return Rgb(116, 57, 52); }

    /** @brief Returns the primary text color. */
    inline ImVec4 Text()    { return Rgb(228, 226, 222); }
    /** @brief Returns the dimmed text color (7.2:1 on hovered rows, 8.6:1 on windows). */
    inline ImVec4 TextDim() { return Rgb(194, 193, 191); }

    /**
     * @brief Applies the Nova editor theme to the active ImGui style.
     */
    inline void Apply()
    {
        ImGuiStyle& style = ImGui::GetStyle();

        // Rounding - boxy, utilitarian (Unreal/tool feel)
        style.WindowRounding    = 4.0f;
        style.ChildRounding     = 4.0f;
        style.FrameRounding     = 4.0f;
        style.PopupRounding     = 6.0f;
        style.GrabRounding      = 4.0f;
        style.ScrollbarRounding = 6.0f;
        style.TabRounding       = 4.0f;

        // Sizing - tighter, denser layout
        style.WindowPadding    = ImVec2(8.0f, 8.0f);
        style.FramePadding     = ImVec2(8.0f, 5.0f);
        style.ItemSpacing      = ImVec2(8.0f, 5.0f);
        style.ItemInnerSpacing = ImVec2(5.0f, 3.0f);
        style.IndentSpacing    = 16.0f;
        style.ScrollbarSize    = 13.0f;
        style.GrabMinSize      = 9.0f;

        // Borders - defined panels like Unreal
        style.WindowBorderSize   = 1.0f;
        style.ChildBorderSize    = 1.0f;
        style.PopupBorderSize    = 1.0f;
        style.FrameBorderSize    = 0.0f;
        style.TabBorderSize      = 0.0f;
        style.TabBarBorderSize   = 1.0f;
        style.TabBarOverlineSize = 2.0f;

        style.WindowMenuButtonPosition = ImGuiDir_None;
        style.WindowTitleAlign         = ImVec2(0.0f, 0.5f);

        style.AntiAliasedLines       = true;
        style.AntiAliasedLinesUseTex = true;
        style.AntiAliasedFill        = true;

        const ImVec4 accent       = Accent();
        const ImVec4 accentHover  = AccentHover();
        const ImVec4 accentActive = AccentActive();

        ImVec4* c = style.Colors;

        // Surfaces
        c[ImGuiCol_WindowBg] = Base();
        c[ImGuiCol_ChildBg]  = Sunken();
        c[ImGuiCol_PopupBg]  = Rgb(44, 44, 44, 0.98f);

        c[ImGuiCol_Border]       = Border();
        c[ImGuiCol_BorderShadow] = Rgb(0, 0, 0, 0.0f);

        // Inputs / frames (recessed, readable)
        c[ImGuiCol_FrameBg]        = Rgb(24, 24, 24);
        c[ImGuiCol_FrameBgHovered] = Rgb(32, 32, 32);
        c[ImGuiCol_FrameBgActive]  = Rgb(38, 38, 38);

        // Title / menu (slightly darker than windows)
        c[ImGuiCol_TitleBg]          = Rgb(18, 18, 18);
        c[ImGuiCol_TitleBgActive]    = Rgb(24, 24, 24);
        c[ImGuiCol_TitleBgCollapsed] = Rgb(18, 18, 18);
        c[ImGuiCol_MenuBarBg]        = Rgb(26, 26, 26);

        // Scrollbar
        c[ImGuiCol_ScrollbarBg]          = Rgb(18, 18, 18, 0.0f);
        c[ImGuiCol_ScrollbarGrab]        = Rgb(78, 78, 78);
        c[ImGuiCol_ScrollbarGrabHovered] = Rgb(104, 104, 104);
        c[ImGuiCol_ScrollbarGrabActive]  = Rgb(130, 130, 130);

        // Accent controls (muted, no strong color)
        c[ImGuiCol_CheckMark]        = accentHover;
        c[ImGuiCol_SliderGrab]       = accent;
        c[ImGuiCol_SliderGrabActive] = accentHover;

        // Buttons
        c[ImGuiCol_Button]        = Rgb(58, 58, 58);
        c[ImGuiCol_ButtonHovered] = Rgb(64, 64, 64);   // text 8.0:1
        c[ImGuiCol_ButtonActive]  = Rgb(50, 50, 50);   // pressed goes darker so text stays readable

        // Headers / selectables / menu items (subtle neutral highlight)
        c[ImGuiCol_Header]        = AccentSoft();
        c[ImGuiCol_HeaderHovered] = Rgb(255, 255, 255, 0.06f);
        c[ImGuiCol_HeaderActive]  = Rgb(66, 133, 244, 0.32f);

        // Separators / grips
        c[ImGuiCol_Separator]        = Rgb(52, 52, 52);
        c[ImGuiCol_SeparatorHovered] = Rgb(120, 118, 112);
        c[ImGuiCol_SeparatorActive]  = accent;

        c[ImGuiCol_ResizeGrip]        = Rgb(255, 255, 255, 0.06f);
        c[ImGuiCol_ResizeGripHovered] = Rgb(255, 255, 255, 0.18f);
        c[ImGuiCol_ResizeGripActive]  = Rgb(255, 255, 255, 0.28f);

        // Tabs: dark recessed inactive tabs, clearly elevated active tab with bright accent overline
        c[ImGuiCol_Tab]                        = Rgb(24, 24, 26);
        c[ImGuiCol_TabHovered]                 = Rgb(58, 66, 82);
        c[ImGuiCol_TabSelected]                = Rgb(50, 60, 78);
        c[ImGuiCol_TabSelectedOverline]        = accent;
        c[ImGuiCol_TabDimmed]                  = Rgb(20, 20, 22);
        c[ImGuiCol_TabDimmedSelected]          = Rgb(44, 50, 62);
        c[ImGuiCol_TabDimmedSelectedOverline]  = Rgb(66, 133, 244, 0.65f);

        // Docking
        c[ImGuiCol_DockingPreview] = Rgb(66, 133, 244, 0.35f);
        c[ImGuiCol_DockingEmptyBg] = Rgb(14, 14, 14);

        // Text
        c[ImGuiCol_Text]           = Text();
        c[ImGuiCol_TextDisabled]   = TextDim();
        c[ImGuiCol_TextSelectedBg] = Rgb(66, 133, 244, 0.35f);
        c[ImGuiCol_NavHighlight]   = accent;

        c[ImGuiCol_ModalWindowDimBg] = Rgb(0, 0, 0, 0.60f);

        // Tables
        c[ImGuiCol_TableHeaderBg]     = Rgb(44, 44, 44);
        c[ImGuiCol_TableBorderStrong] = Rgb(62, 62, 62);
        c[ImGuiCol_TableBorderLight]  = Rgb(48, 48, 48);
        c[ImGuiCol_TableRowBg]        = Rgb(0, 0, 0, 0.0f);
        c[ImGuiCol_TableRowBgAlt]     = Rgb(255, 255, 255, 0.025f);

        // Misc
        c[ImGuiCol_DragDropTarget]        = accentHover;
        c[ImGuiCol_NavWindowingHighlight] = Rgb(255, 255, 255, 0.70f);
        c[ImGuiCol_NavWindowingDimBg]     = Rgb(0, 0, 0, 0.35f);
        c[ImGuiCol_PlotLines]             = accent;
        c[ImGuiCol_PlotLinesHovered]      = accentHover;
        c[ImGuiCol_PlotHistogram]         = Rgb(140, 136, 128);
        c[ImGuiCol_PlotHistogramHovered]  = accentHover;
    }
}