// The .amob stage is rasterized to a texture, even in the D3D11 workbench.
// Render real winding/stencil coverage at 2× in normal workbench sizes,
// rather than smoothing a binary mask or an editor guide after the fact.
std::uint32_t MotionViewportRasterScale(std::uint32_t w, std::uint32_t h) noexcept {
    constexpr std::uint64_t kMaxBasePixels = 640u * 1024u;
    return static_cast<std::uint64_t>(w) * h <= kMaxBasePixels ? 2u : 1u;
}

void RasterizeMotionViewport(
    const aero::PagedRenderTree& tree,
    std::uint32_t w,
    std::uint32_t h,
    std::uint32_t scale,
    std::vector<std::uint8_t>& output,
    aero::Color clear) {
    if (scale != 2u || w == 0u || h == 0u) {
        aero::SoftwareRasterizer::RasterizeTreeToRgba8(tree, w, h, output, clear);
        return;
    }

    thread_local std::vector<std::uint8_t> samples;
    aero::SoftwareRasterizer::RasterizeTreeToRgba8(tree, w * 2u, h * 2u, samples, clear);
    output.resize(static_cast<std::size_t>(w) * h * 4u);
    const std::size_t sampleStride = static_cast<std::size_t>(w) * 8u;
    for (std::uint32_t y = 0u; y < h; ++y) {
        const auto* top = samples.data() + static_cast<std::size_t>(y) * 2u * sampleStride;
        const auto* bottom = top + sampleStride;
        auto* dst = output.data() + static_cast<std::size_t>(y) * w * 4u;
        for (std::uint32_t x = 0u; x < w; ++x, dst += 4, top += 8, bottom += 8) {
            // The rasterizer's framebuffer is premultiplied; average RGB
            // and alpha together so the transparent backdrop stays fringe-free.
            for (std::size_t c = 0u; c < 4u; ++c) {
                const unsigned sum = unsigned(top[c]) + top[c + 4u] + bottom[c] + bottom[c + 4u];
                dst[c] = static_cast<std::uint8_t>((sum + 2u) / 4u);
            }
        }
    }
}


// Dynamic image meshes use normalized source UVs and require a nonzero,
// standalone texture slot. Keep this atlas local to the motion viewport so
// UI sprites can continue using their shared packed atlas unchanged.
aero::UIResourceStore* MotionMeshPreviewResources(const std::filesystem::path& project) {
    thread_local std::filesystem::path lastProject;
    thread_local std::unique_ptr<aero::UIResourceStore> store;
    if (!store || lastProject!=project) {
        lastProject=project;
        store=std::make_unique<aero::UIResourceStore>();
        auto& atlas=store->Images();
        atlas.ConfigureAtlas(aero::ImageAtlas::kDefaultSharedAtlasSize,0u,0u);
        const auto u8=project.generic_u8string();
        atlas.SetBaseDirectory(std::string_view(reinterpret_cast<const char*>(u8.data()),u8.size()));
    }
    return store.get();
}

