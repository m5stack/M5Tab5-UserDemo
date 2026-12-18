#pragma once

#include "card_warp.h"
#include "corners.h"
#include <cmath>

namespace tab5 {

// Fit circular ends in display pixels, after warping. A corner's centre is one
// radius from the end and one normal radius from the curved side.
struct CardContour {
    struct Arc {
        float center, contact;
    };
    struct Row {
        float left, right, depth;
        Arc a, b;

        float inside(float x) const
        {
            // Distance to a circular corner also gives the concentric inner frame.
            const float dx = std::max(a.center - x, x - b.center);
            const float dy = cardRadius - depth;
            if (dx > 0 && depth < (x < a.center ? a : b).contact) {
                return cardRadius - std::sqrt(dx * dx + dy * dy);
            }
            return std::min({depth, x - left, right - x});
        }
    };

    const CardWarp& warp;
    Arc left[2], right[2];

    explicit CardContour(const CardWarp& shape) : warp(shape)
    {
        for (int i = 0; i < 2; ++i) {
            left[i]  = corner(i, 1);
            right[i] = corner(i, -1);
        }
    }

    Arc corner(bool last, int side) const
    {
        const float length = warp.axis.size;
        const bool fromFar = last != warp.reverse;
        const auto x       = [&](CardWarp::Span span) { return side > 0 ? span.start : span.start + span.size; };
        const float delta  = x(warp.farEdge) - x(warp.nearEdge);
        // Solve for the tangent using the derivative of t²(2−t). Done once per corner.
        float low = 0, high = 2 * cardRadius;
        float contact = 0;
        for (int i = 0; i < 12; ++i) {
            contact           = (low + high) * .5f;
            const float t     = fromFar ? 1.f - contact / length : contact / length;
            const float slope = side * delta * (fromFar ? -1.f : 1.f) * t * (4.f - 3.f * t) / length;
            if (contact - cardRadius * slope / std::sqrt(1.f + slope * slope) < cardRadius)
                low = contact;
            else
                high = contact;
        }
        const float t      = last ? 1.f - contact / length : contact / length;
        const float offset = contact - cardRadius;
        return {x(warp.span(t)) + side * std::sqrt(cardRadius * cardRadius - offset * offset), contact};
    }

    Row row(float pos, CardWarp::Span edge) const
    {
        const bool last = pos > warp.axis.size * .5f;
        const float d   = last ? warp.axis.size - pos : pos;
        return {edge.start, edge.start + edge.size, d, left[last], right[last]};
    }
};

}  // namespace tab5
