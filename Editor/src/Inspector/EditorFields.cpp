#include <Editor/Inspector/EditorFields.h>
#include <Editor/FilePicker.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <cmath>
#include <cstdio>
#include <algorithm>

using namespace Nova::Editor;

void EditorFields::pushFieldStyle()
{
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 2.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7.0f, 4.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.094f, 0.094f, 0.094f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.125f, 0.125f, 0.125f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0.15f, 0.15f, 0.15f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.26f, 0.26f, 0.26f, 1.00f));
}

void EditorFields::popFieldStyle()
{
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(3);
}

bool EditorFields::drawToggleSwitch(const char* id, bool& v)
{
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (window->SkipItems)
        return false;

    const float height = ImGui::GetFrameHeight() * 0.78f;
    const float width = height * 1.8f;
    const float radius = 2.0f; // boxy, Unreal-like

    ImVec2 pos = ImGui::GetCursorScreenPos();
    pos.y += (ImGui::GetFrameHeight() - height) * 0.5f;

    ImRect bb(pos, ImVec2(pos.x + width, pos.y + height));
    ImGui::ItemSize(ImVec2(width, ImGui::GetFrameHeight()));
    if (!ImGui::ItemAdd(bb, window->GetID(id)))
        return false;

    bool hovered, held;
    bool pressed = ImGui::ButtonBehavior(bb, window->GetID(id), &hovered, &held);
    if (pressed)
        v = !v;

    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImU32 bgCol = v
        ? ImGui::GetColorU32(hovered ? ImVec4(0.58f, 0.58f, 0.56f, 1.00f) : ImVec4(0.46f, 0.46f, 0.44f, 1.00f))
        : ImGui::GetColorU32(hovered ? ImVec4(0.22f, 0.22f, 0.22f, 1.00f) : ImVec4(0.16f, 0.16f, 0.16f, 1.00f));

    draw->AddRectFilled(bb.Min, bb.Max, bgCol, radius);
    draw->AddRect(bb.Min, bb.Max, ImGui::GetColorU32(ImVec4(0.34f, 0.34f, 0.34f, 1.00f)), radius);

    const float pad = 3.0f;
    ImVec2 knobMin(v ? (bb.Max.x - (bb.Max.y - bb.Min.y) + pad) : (bb.Min.x + pad), bb.Min.y + pad);
    ImVec2 knobMax(v ? (bb.Max.x - pad) : (bb.Min.x + (bb.Max.y - bb.Min.y) - pad), bb.Max.y - pad);
    draw->AddRectFilled(knobMin, knobMax, IM_COL32(228, 226, 222, 255), 1.5f);

    return pressed;
}

bool EditorFields::drawAxisFloat(const char* axisLabel, const char* dragId, float& val,
    float speed, float width, const ImVec4& baseCol, const ImVec4& hoverCol)
{
    bool changed = false;
    float h = ImGui::GetFrameHeight();
    float capW = 20.0f;
    float capGap = 3.0f;
    float dragW = std::max(32.0f, width - capW - capGap);

    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 2.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, ImGui::GetStyle().FramePadding.y));
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleColor(ImGuiCol_Button, baseCol);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hoverCol);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, baseCol);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.92f, 0.92f, 0.90f, 0.95f));

    // Reset axis value on cap click
    if (ImGui::Button(axisLabel, ImVec2(capW, h)))
    {
        val = 0.0f;
        changed = true;
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Click to reset to 0");

    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(3);

    ImGui::SameLine(0.0f, capGap);
    ImGui::SetNextItemWidth(dragW);
    if (ImGui::DragFloat(dragId, &val, speed, 0.0f, 0.0f, "%.2f"))
        changed = true;

    return changed;
}

void EditorFields::beginRow(const char* name)
{
    ++fieldCount;
    ImGui::TableNextRow();
    ImGui::PushID(name);

    ImGui::TableSetColumnIndex(0);
    ImGui::AlignTextToFramePadding();
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.72f, 0.72f, 0.70f, 1.0f));
    ImGui::TextUnformatted(name);
    ImGui::PopStyleColor();

    ImGui::TableSetColumnIndex(1);
}

void EditorFields::endRow()
{
    ImGui::PopID();
}

void EditorFields::Header(const char* label)
{
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.60f, 0.60f, 0.58f, 1.0f));
    ImGui::TextUnformatted(label);
    ImGui::PopStyleColor();
    ImGui::TableSetColumnIndex(1);
}

void EditorFields::ReadOnly(const char* name, const char* value)
{
    beginRow(name);
    ImGui::AlignTextToFramePadding();
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.58f, 0.58f, 0.56f, 1.0f));
    ImGui::TextUnformatted(value);
    ImGui::PopStyleColor();
    endRow();
}

bool EditorFields::drawFloatWidget(float& v, float speed, float vmin, float vmax,
    bool allowInfinity, float infinitySign)
{
    pushFieldStyle();
    bool changed = false;

    if (allowInfinity)
    {
        bool isInf = std::isinf(v);
        float shown = isInf ? 0.0f : v;
        float btnW = 28.0f;

        ImGui::SetNextItemWidth(-(btnW + 4.0f));
        if (isInf)
            ImGui::BeginDisabled();
        if (ImGui::DragFloat("##v", &shown, speed, 0.0f, 0.0f, isInf ? "Infinity" : "%.2f"))
        {
            v = shown;
            changed = true;
        }
        if (isInf)
            ImGui::EndDisabled();

        ImGui::SameLine(0.0f, 4.0f);

        ImGui::PushStyleColor(ImGuiCol_Button, isInf ? ImVec4(0.42f, 0.42f, 0.40f, 1.00f) : ImVec4(0.12f, 0.12f, 0.12f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, isInf ? ImVec4(0.52f, 0.52f, 0.50f, 1.00f) : ImVec4(0.18f, 0.18f, 0.18f, 1.00f));
        if (ImGui::Button("\xE2\x88\x9E##inf", ImVec2(btnW, ImGui::GetFrameHeight())))
        {
            v = !isInf ? (infinitySign * INFINITY) : 0.0f;
            changed = true;
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Toggle Infinity");
        ImGui::PopStyleColor(2);
    }
    else if (vmin != 0.0f || vmax != 0.0f)
    {
        ImGui::PushStyleColor(ImGuiCol_SliderGrab, ImVec4(0.52f, 0.52f, 0.50f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, ImVec4(0.68f, 0.68f, 0.66f, 1.00f));
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::SliderFloat("##v", &v, vmin, vmax, "%.2f"))
            changed = true;
        ImGui::PopStyleColor(2);
    }
    else
    {
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::DragFloat("##v", &v, speed, 0.0f, 0.0f, "%.2f"))
            changed = true;
    }

    popFieldStyle();
    return changed;
}

void EditorFields::Float(const char* name, float* value,
    float speed, float vmin, float vmax, bool allowInfinity, float infinitySign)
{
    beginRow(name);
    if (drawFloatWidget(*value, speed, vmin, vmax, allowInfinity, infinitySign))
        anyChanged = true;
    endRow();
}

void EditorFields::Float(const char* name, std::function<float()> get, std::function<void(float)> set,
    float speed, float vmin, float vmax, bool allowInfinity, float infinitySign)
{
    beginRow(name);
    float v = get();
    if (drawFloatWidget(v, speed, vmin, vmax, allowInfinity, infinitySign))
    {
        set(v);
        anyChanged = true;
    }
    endRow();
}

bool EditorFields::drawIntWidget(int& v, float speed, int vmin, int vmax)
{
    pushFieldStyle();
    bool changed = false;

    if (vmin != 0 || vmax != 0)
    {
        ImGui::PushStyleColor(ImGuiCol_SliderGrab, ImVec4(0.52f, 0.52f, 0.50f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, ImVec4(0.68f, 0.68f, 0.66f, 1.00f));
        ImGui::SetNextItemWidth(-1.0f);
        changed = ImGui::SliderInt("##v", &v, vmin, vmax);
        ImGui::PopStyleColor(2);
    }
    else
    {
        ImGui::SetNextItemWidth(-1.0f);
        changed = ImGui::DragInt("##v", &v, speed);
    }

    popFieldStyle();
    return changed;
}

void EditorFields::Int(const char* name, int* value, float speed, int vmin, int vmax)
{
    beginRow(name);
    if (drawIntWidget(*value, speed, vmin, vmax))
        anyChanged = true;
    endRow();
}

void EditorFields::Int(const char* name, std::function<int()> get, std::function<void(int)> set,
    float speed, int vmin, int vmax)
{
    beginRow(name);
    int v = get();
    if (drawIntWidget(v, speed, vmin, vmax))
    {
        set(v);
        anyChanged = true;
    }
    endRow();
}

bool EditorFields::drawVec2Widget(Vector2& v, float speed)
{
    pushFieldStyle();
    bool changed = false;

    const float gap = 6.0f;
    float availW = ImGui::GetContentRegionAvail().x;
    float halfW = (availW - gap) * 0.5f;

    changed |= drawAxisFloat("X##vec2", "##x", v.x, speed, halfW,
        ImVec4(0.58f, 0.30f, 0.30f, 1.00f), ImVec4(0.68f, 0.36f, 0.36f, 1.00f));
    ImGui::SameLine(0.0f, gap);
    changed |= drawAxisFloat("Y##vec2", "##y", v.y, speed, halfW,
        ImVec4(0.32f, 0.52f, 0.36f, 1.00f), ImVec4(0.38f, 0.60f, 0.42f, 1.00f));

    popFieldStyle();
    return changed;
}

void EditorFields::Vec2(const char* name, Vector2* value, float speed)
{
    beginRow(name);
    if (drawVec2Widget(*value, speed))
        anyChanged = true;
    endRow();
}

void EditorFields::Vec2(const char* name, std::function<Vector2()> get, std::function<void(Vector2)> set,
    float speed)
{
    beginRow(name);
    Vector2 v = get();
    if (drawVec2Widget(v, speed))
    {
        set(v);
        anyChanged = true;
    }
    endRow();
}

bool EditorFields::drawBoolWidget(bool& v)
{
    return drawToggleSwitch("##v", v);
}

void EditorFields::Bool(const char* name, bool* value)
{
    beginRow(name);
    if (drawBoolWidget(*value))
        anyChanged = true;
    endRow();
}

void EditorFields::Bool(const char* name, std::function<bool()> get, std::function<void(bool)> set)
{
    beginRow(name);
    bool v = get();
    if (drawBoolWidget(v))
    {
        set(v);
        anyChanged = true;
    }
    endRow();
}

bool EditorFields::drawStringWidget(std::string& v)
{
    pushFieldStyle();
    char buf[256];
    std::snprintf(buf, sizeof(buf), "%s", v.c_str());

    ImGui::SetNextItemWidth(-1.0f);
    bool changed = false;
    if (ImGui::InputText("##v", buf, sizeof(buf)))
    {
        v = buf;
        changed = true;
    }

    popFieldStyle();
    return changed;
}

void EditorFields::String(const char* name, std::string* value)
{
    beginRow(name);
    if (drawStringWidget(*value))
        anyChanged = true;
    endRow();
}

void EditorFields::String(const char* name, std::function<std::string()> get, std::function<void(std::string)> set)
{
    beginRow(name);
    std::string v = get();
    if (drawStringWidget(v))
    {
        set(v);
        anyChanged = true;
    }
    endRow();
}

bool EditorFields::drawColorWidget(struct Color& v)
{
    pushFieldStyle();
    float col[4] = {
        v.r / 255.0f,
        v.g / 255.0f,
        v.b / 255.0f,
        v.a / 255.0f
    };

    ImGui::SetNextItemWidth(-1.0f);
    bool changed = false;
    if (ImGui::ColorEdit4("##col", col, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf))
    {
        auto toByte = [](float f) -> uint8_t
        {
            return static_cast<uint8_t>(std::clamp(static_cast<int>(std::round(f * 255.0f)), 0, 255));
        };
        v.r = toByte(col[0]);
        v.g = toByte(col[1]);
        v.b = toByte(col[2]);
        v.a = toByte(col[3]);
        changed = true;
    }

    popFieldStyle();
    return changed;
}

void EditorFields::Color(const char* name, struct Color* value)
{
    if (!value) return;
    beginRow(name);
    if (drawColorWidget(*value))
        anyChanged = true;
    endRow();
}

void EditorFields::Color(const char* name, std::function<struct Color()> get, std::function<void(struct Color)> set)
{
    beginRow(name);
    struct Color v = get();
    if (drawColorWidget(v))
    {
        set(v);
        anyChanged = true;
    }
    endRow();
}

void EditorFields::Path(const char* label, std::string* path, const char* filterExt)
{
    pushFieldStyle();
    beginRow(label);

    float btnW = 28.0f;
    ImGui::SetNextItemWidth(-(btnW + 4.0f));

    char buf[512];
    std::snprintf(buf, sizeof(buf), "%s", path->c_str());
    if (ImGui::InputTextWithHint("##v", "None (Asset Path)", buf, sizeof(buf), ImGuiInputTextFlags_EnterReturnsTrue))
    {
        *path = buf;
        anyChanged = true;
    }

    ImGui::SameLine(0.0f, 4.0f);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.11f, 0.12f, 0.14f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.15f, 0.16f, 0.19f, 1.00f));
    if (ImGui::Button("...##browse", ImVec2(btnW, ImGui::GetFrameHeight())) && requestPicker)
    {
        requestPicker("##pickerPath", filterExt ? filterExt : "",
            [this, path](const std::string& picked)
            {
                *path = picked;
                anyChanged = true;
            });
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Browse asset");
    ImGui::PopStyleColor(2);

    endRow();
    popFieldStyle();
}

void EditorFields::Path(const char* label, std::function<std::string()> get, std::function<void(std::string)> set,
    const char* filterExt)
{
    std::string v = get();
    const std::string before = v;
    Path(label, &v, filterExt);
    if (v != before)
        set(v);
}

void EditorFields::Group(const char* label, std::function<void()> body)
{
    Header(label);
    body();
}

bool EditorFields::drawEnumWidget(int& v, const char* const* items, int itemCount)
{
    if (!items || itemCount <= 0)
        return false;

    v = std::clamp(v, 0, itemCount - 1);
    pushFieldStyle();
    bool changed = false;

    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::BeginCombo("##v", items[v]))
    {
        for (int i = 0; i < itemCount; ++i)
        {
            const bool selected = (v == i);
            if (ImGui::Selectable(items[i], selected))
            {
                v = i;
                changed = true;
            }
            if (selected)
                ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }

    popFieldStyle();
    return changed;
}

void EditorFields::Enum(const char* name, int* value, const char* const* items, int itemCount)
{
    beginRow(name);
    if (drawEnumWidget(*value, items, itemCount))
        anyChanged = true;
    endRow();
}

void EditorFields::Enum(const char* name, std::function<int()> get, std::function<void(int)> set,
    const char* const* items, int itemCount)
{
    beginRow(name);
    int v = get();
    if (drawEnumWidget(v, items, itemCount))
    {
        set(v);
        anyChanged = true;
    }
    endRow();
}

void EditorFields::Disabled(bool disabled, std::function<void()> body)
{
    if (disabled)
        ImGui::BeginDisabled();
    body();
    if (disabled)
        ImGui::EndDisabled();
}

void EditorFields::Button(const char* label, std::function<void()> onClick)
{
    ++fieldCount;
    ImGui::TableNextRow();
    ImGui::PushID(label);
    ImGui::TableSetColumnIndex(1);

    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 2.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.20f, 0.20f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.30f, 0.30f, 0.30f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.36f, 0.36f, 0.36f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.30f, 0.30f, 0.30f, 1.00f));

    if (ImGui::Button(label, ImVec2(-1.0f, ImGui::GetFrameHeight() + 2.0f)) && onClick)
        onClick();

    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(2);
    ImGui::PopID();
}