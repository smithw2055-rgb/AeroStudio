// Use subpixel capsule coverage for the draft only. Scan the major axis so
// a long diagonal uses O(length * stroke width), not its entire bounding box.
void DrawMotionPenGuideLine(std::vector<std::uint8_t>& rgba, std::uint32_t w, std::uint32_t h,
    float x0,float y0,float x1,float y1,const StudioColor& col,int thickness) {
    const float dx=x1-x0, dy=y1-y0, length2=dx*dx+dy*dy;
    if (w == 0u || h == 0u || rgba.size() < static_cast<std::size_t>(w)*h*4u ||
        !std::isfinite(length2)) return;
    const bool scanX=std::fabs(dx)>=std::fabs(dy);
    const float a0=scanX?x0:y0, a1=scanX?x1:y1;
    const float b0=scanX?y0:x0, b1=scanX?y1:x1;
    const auto majorLimit=static_cast<int>(scanX?w:h);
    const auto minorLimit=static_cast<int>(scanX?h:w);
    const float fringe=0.5f*static_cast<float>(thickness)+0.5f;
    const float side=1.5f*fringe;
    const int first=std::max(0,static_cast<int>(std::floor(std::min(a0,a1)-fringe)));
    const int last=std::min(majorLimit-1,static_cast<int>(std::ceil(std::max(a0,a1)+fringe)));
    const float ca=col.a;
    const float cr=255.0f*col.r, cg=255.0f*col.g, cb=255.0f*col.b;
    for (int major=first; major<=last; ++major) {
        const float p=static_cast<float>(major)+0.5f;
        const float t=std::fabs(a1-a0)>1e-5f ? std::clamp((p-a0)/(a1-a0),0.0f,1.0f) : 0.0f;
        const float center=b0+(b1-b0)*t;
        const int lo=std::max(0,static_cast<int>(std::floor(center-side)));
        const int hi=std::min(minorLimit-1,static_cast<int>(std::ceil(center+side)));
        for (int minor=lo; minor<=hi; ++minor) {
            const int px=scanX?major:minor, py=scanX?minor:major;
            const float vx=static_cast<float>(px)+0.5f-x0, vy=static_cast<float>(py)+0.5f-y0;
            const float u=length2>1e-8f ? std::clamp((vx*dx+vy*dy)/length2,0.0f,1.0f) : 0.0f;
            const float alpha=ca*std::clamp(fringe-std::hypot(vx-u*dx,vy-u*dy),0.0f,1.0f);
            if (alpha < 0.01f) continue;
            const auto off=(static_cast<std::size_t>(py)*w+static_cast<std::size_t>(px))*4u;
            const float keep=1.0f-alpha;
            rgba[off]=static_cast<std::uint8_t>(cr*alpha+rgba[off]*keep+0.5f);
            rgba[off+1u]=static_cast<std::uint8_t>(cg*alpha+rgba[off+1u]*keep+0.5f);
            rgba[off+2u]=static_cast<std::uint8_t>(cb*alpha+rgba[off+2u]*keep+0.5f);
            rgba[off+3u]=static_cast<std::uint8_t>(255.0f*alpha+rgba[off+3u]*keep+0.5f);
        }
    }
}

void DrawMotionPenDraft(
    std::vector<std::uint8_t>& rgba,
    std::uint32_t w,
    std::uint32_t h,
    const MotionViewportFit& fit,
    const MotionPenDraft& draft) {
    using Anchor = MotionPenDraft::Anchor;
    const auto& anchors = draft.Anchors();
    if (anchors.empty()) return;

    auto screen = [&](float x, float y) -> std::pair<float, float> {
        return {fit.originX + x * fit.scale, fit.originY + y * fit.scale};
    };
    auto line = [&](float x0, float y0, float x1, float y1, const StudioColor& col, int thick) {
        const auto [sx0, sy0] = screen(x0, y0);
        const auto [sx1, sy1] = screen(x1, y1);
        // Account for handles dragged off the artboard without letting a
        // very distant pointer walk millions of offscreen software pixels.
        const float limit = static_cast<float>(std::max(w, h)) * 4.0f;
        const auto bound = [limit](float v) { return std::clamp(v, -limit, limit); };
        DrawMotionPenGuideLine(rgba, w, h, bound(sx0), bound(sy0), bound(sx1), bound(sy1), col, thick);
    };
    auto dot = [&](float x, float y, float r, const StudioColor& col) {
        const auto [sx, sy] = screen(x, y);
        if (!(sx >= -8.0f && sy >= -8.0f && sx <= static_cast<float>(w)+8.0f && sy <= static_cast<float>(h)+8.0f)) return;
        FillRgbaRect(rgba, w, h, sx-r, sy-r, sx+r+1.0f, sy+r+1.0f, col);
    };
    auto segment = [&](const Anchor& a, const Anchor& b, const StudioColor& col, int thick) {
        if (a.handle_x == 0.0f && a.handle_y == 0.0f && b.handle_x == 0.0f && b.handle_y == 0.0f) {
            line(a.x, a.y, b.x, b.y, col, thick);
            return;
        }
        const float screenLength = fit.scale * (std::hypot(a.handle_x,a.handle_y) +
            std::hypot(b.x-b.handle_x-a.x-a.handle_x,b.y-b.handle_y-a.y-a.handle_y) +
            std::hypot(b.handle_x,b.handle_y));
        const int kSteps = static_cast<int>(std::clamp(2.0f*std::sqrt(screenLength),12.0f,96.0f));
        float px = a.x, py = a.y;
        for (int i = 1; i <= kSteps; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kSteps);
            const float u = 1.0f - t;
            const float v0 = u*u*u, v1 = 3.0f*u*u*t, v2 = 3.0f*u*t*t, v3 = t*t*t;
            const float x = v0*a.x + v1*(a.x+a.handle_x) + v2*(b.x-b.handle_x) + v3*b.x;
            const float y = v0*a.y + v1*(a.y+a.handle_y) + v2*(b.y-b.handle_y) + v3*b.y;
            line(px, py, x, y, col, thick);
            px = x;
            py = y;
        }
    };
    constexpr StudioColor trace{0.38f, 0.73f, 1.0f, 1.0f};
    constexpr StudioColor ghost{0.36f, 0.68f, 0.95f, 0.60f};
    constexpr StudioColor tangent{0.40f, 0.75f, 1.0f, 0.70f};
    constexpr StudioColor focus{0.82f, 0.96f, 1.0f, 1.0f};
    const auto hover = draft.Hover();
    const bool closes = hover && draft.NearStart(hover->x, hover->y, 9.0f / fit.scale);
    for (std::size_t i = 1; i < anchors.size(); ++i) segment(anchors[i-1u], anchors[i], trace, 2);
    if (hover && !draft.IsDragging()) segment(anchors.back(), closes ? anchors.front() : *hover, closes ? focus : ghost, 1);
    const auto& active = anchors.back();
    if (active.handle_x != 0.0f || active.handle_y != 0.0f) {
        for (const float sign : {-1.0f, 1.0f}) {
            const float tx = active.x + sign * active.handle_x;
            const float ty = active.y + sign * active.handle_y;
            line(active.x, active.y, tx, ty, tangent, 1);
            dot(tx, ty, 2.0f, focus);
        }
    }
    for (std::size_t i = 0; i < anchors.size(); ++i) {
        const auto& a = anchors[i];
        const float r = i == 0u ? (closes ? 6.0f : 4.0f) : 3.0f;
        dot(a.x, a.y, r+1.0f, StudioColor{0.08f, 0.13f, 0.19f, 1.0f});
        dot(a.x, a.y, r, i == 0u || i+1u == anchors.size() ? focus : trace);
    }
}

