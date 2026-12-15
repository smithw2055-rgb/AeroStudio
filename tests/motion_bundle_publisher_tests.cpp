#include "aero_studio/publish/MotionBundlePublisher.hpp"

#include "aero/motion/MotionBinaryCodec.hpp"
#include "realscript/tooling/Json.h"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace {
namespace fs=std::filesystem;
using namespace aero::motion;
using namespace aero_studio::publish;
using realscript::tooling::Json;
int failures=0;
void Check(bool ok,const char* what) {
    if(!ok) { std::cerr<<"FAIL: "<<what<<'\n'; ++failures; }
}
void Write(const fs::path& p,std::string_view s) {
    std::ofstream f(p,std::ios::binary);
    if(!f.write(s.data(),static_cast<std::streamsize>(s.size()))) throw std::runtime_error("cannot write fixture");
}
std::string Read(const fs::path& p) {
    std::ifstream f(p,std::ios::binary);
    return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};
}
std::vector<std::uint8_t> Source(std::string_view image,std::string_view family) {
    MotionDocumentBuilder b;
    MotionArtboardDef ab{};
    ab.name=b.InternString("Delivery");ab.nodesRange={0,2};b.artboards.push_back(ab);
    MotionNodeDef node{};node.kind=MotionNodeKind::ImageMesh;b.nodes.push_back(node);
    node.kind=MotionNodeKind::Shape;b.nodes.push_back(node);
    MotionMeshDef mesh{};mesh.ownerNodeIdx=0;mesh.imageAssetUri=b.InternString(image);
    b.meshes.push_back(mesh);
    MotionTextDef run{};run.ownerNodeIdx=1;run.text=b.InternString("Delivery");
    run.fontFamily=b.InternString(family);b.texts.push_back(run);
    MotionSpriteFrameDef sprite{}; sprite.ownerNodeIdx=0; sprite.textureUri=b.InternString(image);sprite.sliceName=b.InternString("Card");
    b.spriteFrames.push_back(sprite);
    std::vector<std::uint8_t> out;
    std::string error;
    if(!b.BuildAmobBytes(out,&error)) throw std::runtime_error(error);
    return out;
}
struct Temp {
    fs::path path=fs::temp_directory_path()/("motion-bundle-test-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    Temp() {if(!fs::create_directory(path)) throw std::runtime_error("temp collision");}
    ~Temp(){std::error_code ec; fs::remove_all(path,ec);}
};
}

int main() {
    Temp temp;
    const auto project=temp.path/"project";
    fs::create_directories(project/"fonts");
    fs::create_directories(project/"textures");
    Write(project/"textures/card.png","synthetic fixture image");
    Write(project/"textures/card.png.import","synthetic fixture sprite metadata");
    Write(project/"fonts/card.ttf","synthetic fixture font");
    Write(project/"fonts/license.txt","synthetic fixture license");
    Write(temp.path/"outside.png","do not copy");
    MotionBundleRequest req;
    req.projectRoot=project;
    req.destination=temp.path/"published";
    req.amobBytes=Source("textures/card.png","Bundle Test");
    const auto absent=PublishMotionBundle(req);
    Check(!absent.ok && absent.error.find("Bundle Test")!=std::string::npos && !fs::exists(req.destination),
        "missing font map gives exact name and does not publish");
    Write(project/"motion-fonts.json",R"({ "Bundle Test": { "file":"fonts/card.ttf", "license":"fonts/license.txt" } })");
    auto result=PublishMotionBundle(req);
    if(!result.ok) std::cerr<<result.error<<'\n';
    Check(result.ok && result.assetCount==4,"mesh/sprite dependency is deduplicated and font+license are delivered");
    Check(Read(req.destination/"textures/card.png")=="synthetic fixture image" &&
        Read(req.destination/"fonts/license.txt")=="synthetic fixture license" &&
        Read(req.destination/"textures/card.png.import")=="synthetic fixture sprite metadata",
        "copies dependency bytes at unchanged relative paths");
    const auto native=Read(req.destination/"Animation.amob");
    Check(native==std::string(reinterpret_cast<const char*>(req.amobBytes.data()),req.amobBytes.size()),
        "entry AMOB is preserved byte-for-byte");
    std::string error;
    auto manifest=Json::parse(Read(req.destination/"motion-bundle.json"),error);
    Check(manifest && (*manifest)["format"].stringValue()=="aerostudio-motion-bundle" &&
        (*manifest)["version"].integerValue()==1 && (*manifest)["entry"].stringValue()=="Animation.amob",
        "manifest version and consumer entry are stable");
    bool alias=false,license=false;
    if(manifest) for(auto asset:(*manifest)["assets"].arrayValue()) {
        if(asset["kind"].stringValue()=="font")
            alias=asset["families"].arrayValue().size()==1 && asset["families"].arrayValue()[0].stringValue()=="Bundle Test";
        if(asset["kind"].stringValue()=="license") license=asset["path"].stringValue()=="fonts/license.txt";
    }
    Check(alias && license,"font alias and redistribution license are declared");
    Check(!PublishMotionBundle(req).ok,"does not overwrite a delivered bundle");
    req.destination=temp.path/"missing";
    req.amobBytes=Source("textures/missing.png","");
    result=PublishMotionBundle(req);
    Check(!result.ok && result.error.find("textures/missing.png")!=std::string::npos && !fs::exists(req.destination),
        "required unresolved assets fail before publication");
    req.destination=temp.path/"escape";
    req.amobBytes=Source("../outside.png","");
    result=PublishMotionBundle(req);
    Check(!result.ok && result.error.find("Invalid project-relative")!=std::string::npos && !fs::exists(req.destination),
        "rejects traversal paths");
    std::error_code ec;
    fs::create_symlink(temp.path/"outside.png",project/"textures/link.png",ec);
    if(!ec) {
        req.destination=temp.path/"symlink";
        req.amobBytes=Source("textures/link.png","");
        result=PublishMotionBundle(req);
        Check(!result.ok && result.error.find("outside the project")!=std::string::npos && !fs::exists(req.destination),
            "rejects out-of-project symlink targets");
    }
    req.destination=temp.path/"invalid";
    req.amobBytes={0,1,2,3};
    Check(!PublishMotionBundle(req).ok && !fs::exists(req.destination),"rejects invalid AMOB");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
