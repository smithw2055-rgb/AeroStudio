// Include in the SessionCommands anonymous namespace.
aero::motion::MotionVectorBitmap LoadMotionBitmapForExport(const std::filesystem::path& root,
    std::string_view uri, std::size_t& bytesLeft) {
    namespace fs = std::filesystem;
    if (root.empty() || uri.empty() || uri.size()>1024u || uri.find(':')!=uri.npos ||
        uri.find('\0')!=uri.npos || bytesLeft==0u) return {};
    const auto relative=U8Path(uri);
    if (relative.has_root_path()) return {};
    for (const auto& component:relative) if (component==".." || component==".") return {};
    std::error_code ec;
    const auto project=fs::canonical(root,ec);
    if (ec) return {};
    const auto file=fs::canonical(project/relative,ec);
    if (ec || !fs::is_regular_file(file,ec) || ec) return {};
    const auto checked=file.lexically_relative(project);
    if (checked.empty() || checked.has_root_path() || *checked.begin()=="..") return {};
    constexpr std::uintmax_t kMaxAssetBytes=2u*1024u*1024u;
    const auto size=fs::file_size(file,ec);
    if (ec || size==0u || size>kMaxAssetBytes || size>bytesLeft) return {};
    std::vector<std::uint8_t> encoded(static_cast<std::size_t>(size));
    std::ifstream input(file,std::ios::binary);
    if (!input.read(reinterpret_cast<char*>(encoded.data()),static_cast<std::streamsize>(encoded.size()))) return {};
    const auto kind=aero::DetectImageFormat(encoded.data(),encoded.size());
    if (kind!=aero::ImageFormat::Png && kind!=aero::ImageFormat::Jpeg) return {};
    aero::DecodedImage image;
    if (!aero::DecodeImageFromMemory(encoded.data(),encoded.size(),image) || !image.Valid() ||
        image.width>4096u || image.height>4096u) return {};
    std::string data=kind==aero::ImageFormat::Png?"data:image/png;base64,":"data:image/jpeg;base64,";
    data.reserve(data.size()+((encoded.size()+2u)/3u)*4u);
    constexpr char digits[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (std::size_t i=0;i<encoded.size();i+=3u) {
        const auto block=(std::uint32_t(encoded[i])<<16u) |
            ((i+1u<encoded.size()?std::uint32_t(encoded[i+1u]):0u)<<8u) |
            (i+2u<encoded.size()?std::uint32_t(encoded[i+2u]):0u);
        data+=digits[(block>>18u)&63u];
        data+=digits[(block>>12u)&63u];
        data+=i+1u<encoded.size()?digits[(block>>6u)&63u]:'=';
        data+=i+2u<encoded.size()?digits[block&63u]:'=';
    }
    bytesLeft-=encoded.size();
    return {image.width,image.height,std::move(data)};
}
