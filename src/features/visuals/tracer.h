#pragma once

#include <algorithm>
#include <cmath>

#include "../../menu/imgui/imgui.h"

namespace visuals::tracer
{
    inline void draw(ImDrawList* dl, float sw, float sh, ImVec2 to, ImU32 col, bool outline, float th)
    {
        if (!dl)
            return;

        const ImVec2 from(sw * 0.5f, sh);
        const ImVec2 disp = ImGui::GetIO().DisplaySize;
        const float far_limit = 8.0f * std::max(1.0f, std::max(disp.x, disp.y));
        if (!std::isfinite(to.x) || !std::isfinite(to.y) ||
            std::fabs(to.x) > far_limit || std::fabs(to.y) > far_limit)
            return;

        if (outline)
            dl->AddLine(from, to, IM_COL32(0, 0, 0, 210), th + 1.6f);
        dl->AddLine(from, to, col, th);
    }
}
