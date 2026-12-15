#include "aero_studio/publish/MotionBundlePublisher.hpp"

#include "aero/motion/MotionBinaryCodec.hpp"
#include "realscript/tooling/Json.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <system_error>
#include <utility>

namespace aero_studio::publish {
namespace {
namespace fs=std::filesystem;
using realscript::tooling::Json;
constexpr std::uintmax_t FileLimit=64u*1024u*1024u;
constexpr std::uintmax_t BundleLimit=256u*1024u*1024u;
constexpr std::size_t MapLimit=128u*1024u;

std::string Lower(std::string_view input) {
    std::string s(input);
    for(auto& c:s) if(c>='A'&&c<='Z') c=static_cast<char>(c-'A'+'a');
    return s;
}

bool RelativePortable(std::string_view s,fs::path& out) {
    if(s.empty() || s.size()>2048 || s.front()=='/' || s.back()=='/' ||
        s.find_first_of("\\:%*?\"<>|")!=s.npos) return false;
    for(unsigned char c:s) if(c<32 || c==127) return false;
    std::size_t begin=0;
    while(begin<s.size()) {
        const auto slash=s.find('/',begin);
        const auto part=s.substr(begin,slash==s.npos?s.size()-begin:slash-begin);
        if(part.empty() || part=="." || part==".." || part.back()=='.' || part.back()==' ') return false;
        auto stem=Lower(part.substr(0,part.find('.')));
        if(stem=="con" || stem=="prn" || stem=="aux" || stem=="nul" ||
            (stem.size()==4 && (stem.substr(0,3)=="com" || stem.substr(0,3)=="lpt") &&
             stem.back()>='1' && stem.back()<='9')) return false;
        if(slash==s.npos) break;
        begin=slash+1;
    }
    out=fs::u8path(s.begin(),s.end());
    return !out.has_root_path();
}

bool IsWithin(const fs::path& p,const fs::path& root) {
    auto i=p.begin();
    for(auto r=root.begin();r!=root.end();++r,++i) if(i==p.end() || *i!=*r) return false;
    return i!=p.end();
}

struct Asset {
    fs::path relative,source;
    std::string kind;
    std::uintmax_t bytes=0;
    std::set<std::string> families;
};

struct StageGuard {
    fs::path path;
    ~StageGuard() {
        if(!path.empty()) { std::error_code ec; fs::remove_all(path,ec); }
    }
};

bool Write(const fs::path& p,const char* data,std::size_t size) {
    std::ofstream file(p,std::ios::binary|std::ios::trunc);
    if(!file) return false;
    file.write(data,static_cast<std::streamsize>(size));
    file.close();
    return file.good();
}

} // namespace

MotionBundleResult PublishMotionBundle(const MotionBundleRequest& request) {
    try {
        MotionBundleResult result;
        auto fail=[&](std::string error) {
            result.error=std::move(error);
            return result;
        };
        std::error_code ec;
        if(request.projectRoot.empty() || request.destination.empty() ||
            request.destination.filename().empty() || request.destination.filename()=="." ||
            request.destination.filename()=="..") return fail("Choose an existing project and a new bundle directory.");
        const auto project=fs::canonical(request.projectRoot,ec);
        if(ec || !fs::is_directory(project,ec) || ec) return fail("Project root does not exist or is inaccessible.");
        const auto destAbs=fs::absolute(request.destination,ec);
        if(ec) return fail("Bundle destination is invalid.");
        const auto parent=fs::canonical(destAbs.parent_path(),ec);
        if(ec || !fs::is_directory(parent,ec) || ec) return fail("Bundle parent directory must already exist.");
        const auto destination=parent/destAbs.filename();
        if(fs::exists(fs::symlink_status(destination,ec))) return fail("Bundle destination already exists.");
        if(ec && ec!=std::errc::no_such_file_or_directory) return fail("Bundle destination is inaccessible.");
        ec.clear();

        if(request.amobBytes.empty() || request.amobBytes.size()>FileLimit) return fail("AMOB is empty or exceeds the 64 MiB bundle file limit.");
        aero::motion::MotionDocumentOwner owner;
        std::string codecError;
        if(!aero::motion::DecodeAmobOwned(request.amobBytes.data(),request.amobBytes.size(),owner,&codecError))
            return fail("Cannot package an invalid AMOB: "+codecError);
        const auto& doc=owner.View();
        aero::motion::AmobHeader amobHeader{};
        std::memcpy(&amobHeader,owner.RawBytes(),sizeof(amobHeader));
        if(doc.skippedOptionalSections) result.warnings.emplace_back(
            "Unknown optional AMOB sections are preserved, but their asset dependencies cannot be discovered.");

        std::uintmax_t total=request.amobBytes.size();
        std::map<std::string,Asset> assets;
        auto add=[&](std::string_view uri,std::string_view kind,std::string_view family={}) -> bool {
            fs::path relative;
            if(!RelativePortable(uri,relative)) {
                result.error="Invalid project-relative "+std::string(kind)+" dependency: "+std::string(uri);
                return false;
            }
            const auto path=relative.generic_u8string();
            const auto key=Lower(path);
            if(key=="animation.amob" || key=="motion-bundle.json" ||
                key.rfind("animation.amob/",0)==0 || key.rfind("motion-bundle.json/",0)==0) {
                result.error="Asset conflicts with a reserved bundle file: "+path;
                return false;
            }
            auto it=assets.find(key);
            if(it!=assets.end()) {
                if(it->second.relative!=relative || it->second.kind!=kind) {
                    result.error="Conflicting asset references: "+path;
                    return false;
                }
                if(!family.empty()) it->second.families.emplace(family);
                return true;
            }
            const auto source=fs::canonical(project/relative,ec);
            if(ec || !fs::is_regular_file(source,ec) || ec) {
                result.error="Missing "+std::string(kind)+" dependency: "+path;
                return false;
            }
            if(!IsWithin(source,project)) {
                result.error="Dependency resolves outside the project: "+path;
                return false;
            }
            const auto bytes=fs::file_size(source,ec);
            if(ec || bytes==0 || bytes>FileLimit || total>BundleLimit-bytes || assets.size()>=4096u) {
                result.error="Empty, inaccessible, or over-budget dependency: "+path;
                return false;
            }
            Asset asset{relative,source,std::string(kind),bytes,{}};
            if(!family.empty()) asset.families.emplace(family);
            assets.emplace(key,std::move(asset));
            total+=bytes;
            return true;
        };

        for(const auto& mesh:doc.meshes) {
            if(mesh.imageAssetUri.byteLen && !add(doc.ResolveString(mesh.imageAssetUri),"image")) return result;
        }
        for(const auto& sprite:doc.spriteFrames) {
            const auto texture=doc.ResolveString(sprite.textureUri);
            if(sprite.textureUri.byteLen && !add(texture,"image")) return result;
            if(sprite.textureUri.byteLen && sprite.sliceName.byteLen && !add(std::string(texture)+".import","sprite-import")) return result;
        }
        bool shaders=false;
        for(const auto& paint:doc.paints) {
            if(paint.customShaderUri.byteLen) {
                if(!add(doc.ResolveString(paint.customShaderUri),"shader")) return result;
                shaders=true;
            }
        }
        if(shaders) result.warnings.emplace_back(
            "Direct shader files were copied; shader includes and execution support are not verified by this publisher.");

        std::map<std::string,std::vector<MotionBundleFont>> fonts;
        const auto mapping=project/"motion-fonts.json";
        if(fs::exists(fs::symlink_status(mapping,ec))) {
            const auto source=fs::canonical(mapping,ec);
            if(ec || !IsWithin(source,project) || !fs::is_regular_file(source,ec) || ec)
                return fail("motion-fonts.json must be a regular project-local file.");
            const auto size=fs::file_size(source,ec);
            if(ec || size>MapLimit) return fail("motion-fonts.json exceeds the 128 KiB limit or is unreadable.");
            std::ifstream f(source,std::ios::binary);
            if(!f) return fail("Could not read motion-fonts.json.");
            std::string bytes(static_cast<std::size_t>(size),'\0');
            if(!bytes.empty() && !f.read(bytes.data(),static_cast<std::streamsize>(bytes.size())))
                return fail("Could not read motion-fonts.json.");
            if(f.peek()!=std::ifstream::traits_type::eof())
                return fail("motion-fonts.json changed while being read.");
            if(bytes.compare(0,3,"\xef\xbb\xbf")==0) bytes.erase(0,3);
            std::string error;
            const auto map=Json::parse(bytes,error);
            if(!map || !map->isObject()) return fail("motion-fonts.json must map font families to project-relative font paths: "+error);
            for(const auto& [family,uri]:map->objectValue()) {
                const Json* file=uri.isString() ? &uri : uri.find("file");
                const Json* license=uri.isObject() ? uri.find("license") : nullptr;
                if(family.empty() || !file || !file->isString() || file->stringValue().empty() ||
                    (license && (!license->isString() || license->stringValue().empty())))
                    return fail("motion-fonts.json contains an invalid font mapping: "+family);
                fonts[family].push_back({family,fs::u8path(file->stringValue()),
                    license ? fs::u8path(license->stringValue()) : fs::path{}});
            }
        } else if(ec && ec!=std::errc::no_such_file_or_directory) {
            return fail("Could not inspect motion-fonts.json.");
        }
        std::set<std::string> explicitFamilies;
        for(const auto& font:request.fonts) {
            if(font.family.empty() || font.projectPath.empty()) return fail("An explicit font mapping has no alias or path.");
            if(explicitFamilies.insert(font.family).second) fonts.erase(font.family);
            fonts[font.family].push_back(font);
        }
        std::set<std::string> usedFamilies;
        for(const auto& run:doc.texts) {
            if(run.text.byteLen) usedFamilies.emplace(doc.ResolveString(run.fontFamily));
        }
        if(usedFamilies.erase("")) result.warnings.emplace_back(
            "Text with no explicit font family uses the host default; exact typography across hosts is not guaranteed.");
        for(const auto& family:usedFamilies) {
            const auto it=fonts.find(family);
            if(it==fonts.end()) return fail("Missing font mapping for '"+family+"'. Add it to project motion-fonts.json.");
            for(const auto& font:it->second) {
                const auto& path=font.projectPath;
                const auto ext=Lower(path.extension().generic_u8string());
                if(ext!=".ttf" && ext!=".otf") return fail("Unsupported font file for '"+family+"': "+path.generic_u8string());
                if(!add(path.generic_u8string(),"font",family)) return result;
                if(!font.licensePath.empty() && !add(font.licensePath.generic_u8string(),"license")) return result;
            }
        }

        const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
        StageGuard stage;
        for(unsigned n=0;n<8;++n) {
            const auto candidate=parent/(".motion-bundle-stage-"+std::to_string(stamp)+"-"+std::to_string(n));
            if(fs::create_directory(candidate,ec)) { stage.path=candidate; break; }
            if(ec) return fail("Cannot create bundle staging directory: "+ec.message());
        }
        if(stage.path.empty()) return fail("Could not allocate a unique bundle staging directory.");
        for(const auto& [_,asset]:assets) {
            const auto target=stage.path/asset.relative;
            fs::create_directories(target.parent_path(),ec);
            if(ec || !fs::copy_file(asset.source,target,fs::copy_options::none,ec) || ec ||
                fs::file_size(target,ec)!=asset.bytes || ec)
                return fail("Could not copy or source changed during publication: "+asset.relative.generic_u8string());
        }
        Json::Array listed,warnings;
        for(const auto& [_,asset]:assets) {
            Json item=Json::Object{
                {"path",asset.relative.generic_u8string()},{"kind",asset.kind},
                {"bytes",static_cast<std::int64_t>(asset.bytes)}};
            if(!asset.families.empty()) {
                Json::Array families;
                for(const auto& family:asset.families) families.emplace_back(family);
                item["families"]=std::move(families);
            }
            listed.push_back(std::move(item));
        }
        for(const auto& warning:result.warnings) warnings.emplace_back(warning);
        const auto manifest=Json(Json::Object{
            {"format","aerostudio-motion-bundle"},{"version",1},
            {"amobVersion",static_cast<std::int64_t>(amobHeader.version)},
            {"entry","Animation.amob"},{"assets",std::move(listed)},{"warnings",std::move(warnings)}}).dump()+"\n";
        if(!Write(stage.path/"Animation.amob",reinterpret_cast<const char*>(request.amobBytes.data()),request.amobBytes.size()) ||
            !Write(stage.path/"motion-bundle.json",manifest.data(),manifest.size()))
            return fail("Could not write AMOB or bundle manifest.");
        if(fs::exists(fs::symlink_status(destination,ec))) return fail("Bundle destination appeared during publication.");
        if(ec && ec!=std::errc::no_such_file_or_directory) return fail("Bundle destination is inaccessible.");
        fs::rename(stage.path,destination,ec);
        if(ec) return fail("Could not publish bundle directory: "+ec.message());
        stage.path.clear();
        result.ok=true;
        result.assetCount=assets.size();
        return result;
    } catch(const std::exception& ex) {
        MotionBundleResult result;
        result.error=std::string("Could not publish motion bundle: ")+ex.what();
        return result;
    }
}

} // namespace aero_studio::publish
