#pragma once

#include <algorithm>
#include <optional>
#include <string_view>
#include <utility>

#include "render/canvas_rgb565.h"

namespace tt {

struct ControlShape {
    PixelRect area;
    int radius{};

    bool contains(Pixels at) const
    {
        if (!area.contains(at.x, at.y)) {
            return false;
        }
        const int r = std::min(radius, (std::min(area.w, area.h) - 1) / 2);
        const int dx = at.x - std::clamp(at.x, area.x + r, area.x + area.w - 1 - r);
        const int dy = at.y - std::clamp(at.y, area.y + r, area.y + area.h - 1 - r);
        return dx * dx + dy * dy <= r * r;
    }
};

struct ControlGeometry {
    ControlShape draw;
    ControlShape hit = draw;
    std::optional<PixelRect> clip;

    bool contains(Pixels at) const
    {
        return (!clip || clip->contains(at.x, at.y)) && hit.contains(at);
    }
};

#ifndef ESP_PLATFORM
struct ControlDescription {
    std::string_view id;
    std::string_view label;
    ControlGeometry geometry;
    bool visible = true;
    bool enabled = true;
    bool landmark = false;
};

using ControlVisitor = void (*)(void*, const ControlDescription&);

struct ControlInspectionSink {
    void* context{};
    ControlVisitor visit{};
    bool measure_text{};
};

inline thread_local ControlInspectionSink control_inspection_sink{};

class ControlInspection {
public:
    ControlInspection(void* context, ControlVisitor visit, bool measure_text = false)
        : previous_(std::exchange(control_inspection_sink, {context, visit, measure_text}))
    {
    }

    ~ControlInspection() { control_inspection_sink = previous_; }
    ControlInspection(const ControlInspection&) = delete;
    ControlInspection& operator=(const ControlInspection&) = delete;

private:
    ControlInspectionSink previous_;
};

inline bool control_inspection_active()
{
    return control_inspection_sink.visit != nullptr;
}

inline void describe_control(const ControlDescription& description)
{
    if (const auto visit = control_inspection_sink.visit) {
        visit(control_inspection_sink.context, description);
    }
}
#endif

}
