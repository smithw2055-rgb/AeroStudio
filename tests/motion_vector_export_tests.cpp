#include "aero/render/ImageDecoders.hpp"
#include "aero/render/FontAtlas.hpp"
#include "aero_studio/motion/MotionVectorExport.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {

int failures = 0;
void Check(bool condition, const char* expectation) {
    if (!condition) {
        std::cerr << "Export test failed: " << expectation << '\n';
        ++failures;
    }
}

bool Has(const std::string& body, std::string_view value) {
    return body.find(value) != std::string::npos;
}

} // namespace

int main() {
    using namespace aero::motion;
    MotionArtboardDef artboard;
    artboard.width = 120;
    artboard.height = 80;
    artboard.name.byteLen = 5;
    artboard.nodesRange = {0, 2};
    artboard.clipsRange = {0, 1};
    artboard.stateMachinesRange = {0, 1};
    MotionNodeDef nodes[2];
    nodes[0].kind = MotionNodeKind::Shape;
    nodes[0].pathsRange = {0, 3};
    nodes[0].paintsRange = {0, 1};
    nodes[0].parentNodeIdx = 1;
    nodes[0].name = {5, 6, 0};
    nodes[1].x = 17;
    MotionPathDef paths[3];
    paths[0].kind = MotionPathKind::Rectangle;
    paths[0].width = 40;
    paths[0].height = 20;
    paths[1].kind = MotionPathKind::Ellipse;
    paths[1].width = 20;
    paths[1].height = 10;
    paths[2].verticesRange = {0, 2};
    paths[2].closed = 0;
    MotionPathVertexDef vertices[2];
    vertices[0].x = 300;
    vertices[0].y = 5;
    vertices[1].x = 310;
    vertices[1].y = 7;
    MotionPaintDef paint;
    paint.style = MotionPaintStyle::Solid;
    paint.solidArgb = 0x80FF0102u;
    MotionClipDef clip;
    clip.fps = 24;
    clip.durationSec = 2;
    clip.workEndSec = 2;
    clip.loopMode = MotionLoopMode::PingPong;
    clip.tracksRange = {0, 3};
    MotionTrackDef tracks[3];
    tracks[0].propTarget = MotionPropTarget::RotationRad;
    tracks[0].targetNodeIdx = 0;
    tracks[0].keyFramesRange = {0, 3};
    tracks[1].propTarget = MotionPropTarget::Opacity;
    tracks[1].targetNodeIdx = 0;
    tracks[1].keyFramesRange = {3, 2};
    tracks[2].propTarget = MotionPropTarget::Width;
    tracks[2].targetNodeIdx = 0;
    MotionKeyFrameDef keys[5];
    keys[0].interpKind = MotionInterpKind::Hold;
    keys[1].timeSec = 1;
    keys[1].scalarValue = 1;
    keys[1].interpKind = MotionInterpKind::CubicBezier;
    keys[2].timeSec = 2;
    keys[2].scalarValue = 2;
    keys[3].scalarValue = 1;
    keys[4].timeSec = 2;
    keys[4].scalarValue = 0.25f;
    const char names[] = "A<&x>Q\"ui&d";
    MotionDocumentView doc;
    doc.artboards = {&artboard, 1};
    doc.nodes = {nodes, 2};
    doc.paths = {paths, 3};
    doc.pathVertices = {vertices, 2};
    doc.paints = {&paint, 1};
    doc.clips = {&clip, 1};
    doc.tracks = {tracks, 3};
    doc.keyFrames = {keys, 5};
    doc.stringPool = {names, sizeof(names) - 1};

    const auto svg = ExportMotionSvg(doc, 0);
    Check(svg.ok && svg.error.empty(), "SVG exported");
    Check(svg.warnings.size() >= 2, "SVG reports unsupported state machine and track");
    Check(Has(svg.text, "data-amob-fps=\"24\"") && Has(svg.text, "data-amob-duration=\"2\""), "SVG timing metadata");
    Check(Has(svg.text, "steps(1,end)") && Has(svg.text, "cubic-bezier(") &&
          Has(svg.text, "infinite alternate"), "SVG hold, cubic and ping-pong");
    Check(Has(svg.text, "rgb(255,1,2)") && Has(svg.text, "M300 5L310 7") &&
          Has(svg.text, "translateX(17px)"), "SVG paint, path and parent transform");
    Check(Has(svg.text, "A&lt;&amp;x&gt;") && Has(svg.text, "Q&quot;ui&amp;d"), "SVG XML escaping");

    const auto lottie = ExportMotionLottie(doc, 0);
    Check(lottie.ok && lottie.error.empty(), "Lottie exported");
    Check(lottie.warnings.size() >= 3, "Lottie reports clip player and skipped semantics");
    Check(Has(lottie.text, "\"fr\":24,\"ip\":0,\"op\":48") &&
          Has(lottie.text, "\"t\":24") && Has(lottie.text, "\"h\":1"), "Lottie frames and hold");
    Check(Has(lottie.text, "\"ty\":\"sh\"") && Has(lottie.text, "\"ty\":\"fl\"") &&
          Has(lottie.text, "\"ty\":\"tr\"") && Has(lottie.text, "Q\\\"ui&d"), "Lottie shapes, fill, transform, escaping");

    Check(!ExportMotionLottie(doc, 1).ok && !ExportMotionSvg(doc, 0, 1).ok, "invalid selections rejected");
    artboard.clipsRange = {};
    const auto still = ExportMotionSvg(doc, 0);
    Check(still.ok && !Has(still.text, "@keyframes"), "clipless artboard renders static SVG");
    MotionPaintStopDef stops[2];
    stops[0].position = 1;
    stops[0].argb = 0x800000FFu;
    stops[1].position = 0;
    stops[1].argb = 0xFFFF0000u;
    MotionPaintDef paints[3]{paint, paint, paint};
    paints[1].style = MotionPaintStyle::LinearGradient;
    paints[1].gradX1 = 10;
    paints[1].stopsRange = {0, 2};
    paints[2].style = MotionPaintStyle::RadialGradient;
    paints[2].isStroke = 1;
    paints[2].gradX1 = 6;
    paints[2].gradY1 = 8;
    paints[2].stopsRange = {0, 2};
    nodes[0].paintsRange = {0, 3};
    doc.paints = {paints, 3};
    doc.paintStops = {stops, 2};
    const auto svgGrad = ExportMotionSvg(doc, 0);
    Check(svgGrad.ok && Has(svgGrad.text, "<linearGradient ") && Has(svgGrad.text, "<radialGradient ") &&
          Has(svgGrad.text, " r=\"10\"") && Has(svgGrad.text, "offset=\"0\" stop-color=\"rgb(255,0,0)\""),
          "SVG linear and radial gradients use user-space coordinates and sorted stops");
    const auto svgFill = svgGrad.text.find("fill=\"url(#amob-grad-1)\"");
    const auto svgStroke = svgGrad.text.find("stroke=\"url(#amob-grad-2)\"");
    Check(svgFill != std::string::npos && svgStroke != std::string::npos && svgFill < svgStroke,
          "SVG keeps the source paint order");
    const auto lottieGrad = ExportMotionLottie(doc, 0);
    const auto lottieFill = lottieGrad.text.find("\"ty\":\"gf\"");
    const auto lottieStroke = lottieGrad.text.find("\"ty\":\"gs\"");
    Check(lottieGrad.ok && lottieFill != std::string::npos && lottieStroke != std::string::npos &&
          lottieStroke < lottieFill && Has(lottieGrad.text, "\"g\":{\"p\":2") &&
          Has(lottieGrad.text, "[0,1,0,0,1,0,0,1,0,1,1,0.501960784314]"),
          "Lottie gradients encode paint stacking and sorted RGB and alpha stops");
    nodes[0].paintsRange = {0, 1};
    doc.paints = {&paint, 1};
    paint.style = MotionPaintStyle::CustomShader;
    Check(!ExportMotionSvg(doc, 0).ok, "no supported paint reports failure, not a blank export");
    // A transformed hard mask clips an animated target at the artwork/layer level.
    MotionArtboardDef boards[2];
    boards[0].nodesRange = {0, 3};
    boards[1].nodesRange = {3, 2};
    boards[1].width = 100;
    boards[1].height = 60;
    boards[1].originX = 0.5f;
    MotionNodeDef composition[5];
    composition[0].kind = MotionNodeKind::Shape;
    composition[0].pathsRange = {0, 1};
    composition[0].paintsRange = {0, 1};
    composition[0].clipsRange = {0, 1};
    composition[1].pathsRange = {1, 1};
    composition[1].x = 10;
    composition[2].kind = MotionNodeKind::NestedArtboard;
    composition[2].targetArtboardIdx = 1;
    composition[2].x = 80;
    composition[3].kind = MotionNodeKind::Shape;
    composition[3].pathsRange = {0, 1};
    composition[3].paintsRange = {0, 1};
    composition[4].kind = MotionNodeKind::NestedArtboard;
    composition[4].targetArtboardIdx = 0; // recursive reference should warn and stop
    MotionClipRefDef mask;
    mask.sourceNodeIdx = 1;
    mask.evenOdd = 1;
    paint.style = MotionPaintStyle::Solid;
    doc.artboards = {boards, 2};
    doc.nodes = {composition, 5};
    doc.clipRefs = {&mask, 1};
    const auto svgPackage = ExportMotionSvg(doc, 0);
    Check(svgPackage.ok && Has(svgPackage.text, "<clipPath id=\"amob-mask-1\"") &&
          Has(svgPackage.text, "clip-path=\"url(#amob-mask-1)\"") &&
          Has(svgPackage.text, "clip-rule=\"evenodd\""), "SVG embeds static hard masks");
    Check(Has(svgPackage.text, "width=\"100\" height=\"60\"") &&
          Has(svgPackage.text, "translateX(80px)") && !svgPackage.warnings.empty(),
          "SVG packs nested artboard geometry and reports cyclic references");
    const auto lottiePackage = ExportMotionLottie(doc, 0);
    Check(lottiePackage.ok && Has(lottiePackage.text, "\"hasMask\":true,\"masksProperties\":[") &&
          Has(lottiePackage.text, "\"mode\":\"a\",\"pt\":{\"a\":0,\"k\":{\"c\":true"),
          "Lottie encodes native layer masks");
    Check(Has(lottiePackage.text, "\"assets\":[{\"id\":\"amob-comp-2\",\"layers\":[") &&
          Has(lottiePackage.text, "\"ty\":0,\"refId\":\"amob-comp-2\",\"w\":100,\"h\":60"),
          "Lottie packs and references native precomposition assets");
    MotionTextDef svgText;
    svgText.ownerNodeIdx = 0;
    svgText.text = {0,5,0};
    svgText.fontFamily = {5,6,0};
    svgText.italic = 1;
    svgText.anchor = 1;
    doc.texts = {&svgText,1};
    composition[1].paintsRange = {0,1};
    mask.maskMode = MotionMaskMode::Luminance;
    const auto svgSemantic = ExportMotionSvg(doc,0);
    Check(svgSemantic.ok && Has(svgSemantic.text, "<text xml:space=\"preserve\"") &&
        Has(svgSemantic.text, "text-anchor=\"middle\"") && Has(svgSemantic.text, "font-style=\"italic\"") &&
        Has(svgSemantic.text,"A&lt;&amp;x&gt;"), "SVG retains and escapes native text");
    Check(Has(svgSemantic.text,"<mask id=\"amob-paint-mask-1\"") &&
        Has(svgSemantic.text,"mask-type:luminance") && Has(svgSemantic.text,"mask=\"url(#amob-paint-mask-1)\"") &&
        !Has(svgSemantic.text,"<clipPath"), "SVG painted mask uses luminance rather than hard clip");
    const auto lottieSemantic = ExportMotionLottie(doc,0);
    bool paintedWarning = false, textWarning = false;
    for (const auto& warning : lottieSemantic.warnings) {
        paintedWarning = paintedWarning || Has(warning,"Painted alpha/luminance masks");
        textWarning = textWarning || Has(warning,"Semantic text is omitted");
    }
    Check(lottieSemantic.ok && paintedWarning && textWarning && !Has(lottieSemantic.text,"masksProperties"),
        "Lottie warns instead of silently converting semantic text or painted masks");
    MotionTextPathDef pathText;
    pathText.ownerNodeIdx = 0;
    pathText.pathNodeIdx = 0;
    pathText.pathIndex = 0;
    pathText.startOffset = 0.25f;
    pathText.offsetIsPercent = 1;
    doc.textPaths = {&pathText, 1};
    const auto svgPathText = ExportMotionSvg(doc, 0);
    Check(svgPathText.ok && Has(svgPathText.text,"<path id=\"amob-text-path-1\"") &&
        Has(svgPathText.text,"<textPath href=\"#amob-text-path-1\" startOffset=\"25%\">A&lt;&amp;x&gt;</textPath>"),
        "SVG emits native text-on-path with reference and percentage offset");
    const auto lottiePathText = ExportMotionLottie(doc, 0);
    bool pathTextWarning=false;
    for (const auto& warning : lottiePathText.warnings)
        pathTextWarning = pathTextWarning || Has(warning,"Text-on-path is not represented");
    Check(pathTextWarning,"Lottie explicitly warns about text-on-path");
#ifdef _WIN32
    aero::FontAtlas pathFont;
    if (pathFont.LoadTrueTypeFontFromFile("C:/Windows/Fonts/arial.ttf","Export Test Arial",true)) {
        const char proofText[]="HExport Test Arial";
        const auto savedPool=doc.stringPool;
        const auto savedText=svgText;
        doc.stringPool={proofText,sizeof(proofText)-1};
        doc.irLayoutHash64=ComputeMotionIrLayoutHash64();
        svgText.text={0,1,0};
        svgText.fontFamily={1,17,0};
        svgText.italic=0;
        svgText.anchor=0;
        svgText.fontSize=9;
        const auto savedPaints=composition[0].paintsRange;
        composition[0].paintsRange={};
        composition[0].x=80;
        composition[0].y=40;
        MotionVectorExportOptions textOptions;
        textOptions.fontAtlas=&pathFont;
        const auto portableText=ExportMotionLottie(doc,0,0xffffffffu,textOptions);
        Check(portableText.ok && Has(portableText.text,"\"nm\":\"Outlined path text\"") &&
            !Has(portableText.text,"\"ty\":5"), "Known native font outlines produce font-independent Lottie paths");
        composition[0].paintsRange=savedPaints;
        composition[0].x=0;
        composition[0].y=0;
        doc.stringPool=savedPool;
        svgText=savedText;
    }
#endif
    doc.textPaths = {};
    {
        aero::FontAtlas fonts;
        const std::string fontPath = std::string(AEROSTUDIO_ROOT_DIR) + "/tests/motion_delivery/MotionDeliveryCjk.ttf";
        Check(fonts.LoadTrueTypeFontFromFile(fontPath,"Export Test CJK",true),
            "checked-in CJK font fixture is loadable");
        const auto savedPool = doc.stringPool;
        const auto savedText = svgText;
        constexpr char text[] = u8"\u4E2D\n\u6587";
        const std::string pool = std::string(text) + "Export Test CJK";
        doc.stringPool = {pool.data(),pool.size()};
        svgText.text = {0,sizeof(text)-1,0};
        svgText.fontFamily = {sizeof(text)-1,15,0};
        svgText.italic = 0;
        svgText.anchor = 1;
        svgText.fontSize = 100;
        svgText.argb = 0x8044AA11u;
        MotionVectorExportOptions options;
        options.fontAtlas = &fonts;
        const auto outlined = ExportMotionLottie(doc,0,kMotionInvalidIndex,options);
        const auto outlineStart = outlined.text.find("\"nm\":\"Outlined text\"");
        const auto hasFirstVertex = [&](double targetX, double targetY) {
            constexpr std::string_view prefix = "\"v\":[[";
            auto cursor = outlineStart;
            while ((cursor = outlined.text.find(prefix,cursor)) != std::string::npos) {
                cursor += prefix.size();
                char* end = nullptr;
                const double x = std::strtod(outlined.text.c_str()+cursor,&end);
                if (*end != ',') continue;
                const double y = std::strtod(end+1,&end);
                if (*end == ']' && std::abs(x-targetX)<0.01 && std::abs(y-targetY)<0.01) return true;
            }
            return false;
        };
        Check(outlined.ok && outlineStart != std::string::npos && !Has(outlined.text,"\"ty\":5") &&
              hasFirstVertex(-39,-28) && hasFirstVertex(-5,29),
              "Lottie outlines Chinese glyphs with centered multiline native placement");
        svgText.fontFamily = {};
        const auto defaultText = ExportMotionLottie(doc,0,kMotionInvalidIndex,options);
        Check(defaultText.ok && Has(defaultText.text,"\"nm\":\"Outlined text\""),
            "Lottie uses the registered preview default face for an empty family");
        const std::string incomplete = u8"\u4E2DA";
        doc.stringPool = {incomplete.data(),incomplete.size()};
        svgText.text = {0,static_cast<std::uint32_t>(incomplete.size()),0};
        const auto missing = ExportMotionLottie(doc,0,kMotionInvalidIndex,options);
        bool warned=false;
        for (const auto& warning : missing.warnings)
            warned = warned || Has(warning,"Semantic text is omitted");
        Check(missing.ok && warned && !Has(missing.text,"\"nm\":\"Outlined text\""),
            "Lottie omits the complete run rather than drawing half of an unsupported or fallback run");
        doc.stringPool=savedPool;
        svgText=savedText;
    }
    doc.texts = {};

    // Importer-addressed stop animation: the source object is an AMOB component node.
    boards[0].nodesRange = {0, 2};
    boards[0].clipsRange = {0, 1};
    composition[0].clipsRange = {};
    composition[1].sourceObjectId = 1;
    doc.artboards = {boards, 1};
    doc.paints = {&paints[1], 1};
    stops[0].sourceObjectId = 1;
    clip.tracksRange = {0, 1};
    tracks[0].targetNodeIdx = 1;
    tracks[0].propTarget = MotionPropTarget::StopColor;
    tracks[0].valueKind = MotionTrackValueKind::ColorRgba;
    tracks[0].keyFramesRange = {0, 2};
    keys[0].rgbaOrU32 = 0xFFFF0000u;
    keys[1].rgbaOrU32 = 0x8000FF00u;
    const auto svgColor = ExportMotionSvg(doc, 0);
    const auto lottieColor = ExportMotionLottie(doc, 0);
    Check(svgColor.ok && Has(svgColor.text, "@keyframes amob-stop-") &&
          Has(svgColor.text, "stop-color:rgb(0,255,0)"), "SVG animates imported gradient stop color");
    Check(lottieColor.ok && Has(lottieColor.text, "\"g\":{\"p\":2,\"k\":{\"a\":1") &&
          Has(lottieColor.text, "\"t\":24"), "Lottie embeds keyed gradient vectors");
    // Source track moves a separately parented bone. Its packed influence must
    // produce actual exported vertex movement, not just a moving bone transform.
    MotionArtboardDef skinBoard;
    skinBoard.nodesRange = {0, 2};
    skinBoard.clipsRange = {0, 1};
    MotionNodeDef skinNodes[2];
    skinNodes[0].kind = MotionNodeKind::Shape;
    skinNodes[0].pathsRange = {0, 1};
    skinNodes[0].paintsRange = {0, 1};
    skinNodes[1].kind = MotionNodeKind::Bone;
    MotionPathDef skinPath;
    skinPath.closed = 0;
    skinPath.verticesRange = {0, 2};
    skinPath.skinBonesRange = {0, 2};
    MotionPathVertexDef skinVertices[2];
    skinVertices[1].x = 12;
    for (auto& vertex : skinVertices) {
        vertex.vertexFlags = 8;
        vertex.boneIndicesPacked = 1;
        vertex.boneWeightsPacked = 255;
    }
    MotionSkinBoneDef bones[2];
    bones[1].boneNodeIdx = 1;
    MotionClipDef skinClip;
    skinClip.fps = 2;
    skinClip.tracksRange = {0,1};
    MotionTrackDef boneX;
    boneX.targetNodeIdx = 1;
    boneX.propTarget = MotionPropTarget::X;
    boneX.keyFramesRange = {0,2};
    MotionKeyFrameDef boneKeys[2];
    boneKeys[1].timeSec = 1;
    boneKeys[1].scalarValue = 20;
    MotionDocumentView skinDoc;
    skinDoc.irLayoutHash64 = ComputeMotionIrLayoutHash64();
    skinDoc.artboards = {&skinBoard,1};
    skinDoc.nodes = {skinNodes,2};
    skinDoc.paths = {&skinPath,1};
    skinDoc.pathVertices = {skinVertices,2};
    skinDoc.skinBones = {bones,2};
    skinDoc.paints = {&paint,1};
    skinDoc.clips = {&skinClip,1};
    skinDoc.tracks = {&boneX,1};
    skinDoc.keyFrames = {boneKeys,2};
    const auto svgSkin = ExportMotionSvg(skinDoc,0);
    Check(svgSkin.ok && Has(svgSkin.text, "attributeName=\"d\"") &&
        Has(svgSkin.text, "keyTimes=\"0;0.5;1\"") &&
        Has(svgSkin.text, "M10 0C10 0 22 0 22 0"), "SVG bakes the runtime weighted midpoint");
    const auto lottieSkin = ExportMotionLottie(skinDoc,0);
    Check(lottieSkin.ok && Has(lottieSkin.text, "\"ty\":\"sh\",\"ks\":{\"a\":1") &&
        Has(lottieSkin.text, "\"t\":1,\"s\":[{\"c\":false,\"v\":[[10,0],[22,0]]"),
        "Lottie vertex key matches the runtime weighted midpoint");
    MotionMeshDef mesh;
    mesh.ownerNodeIdx = 0;
    mesh.imageAssetUri = {0,12,0};
    mesh.verticesRange = {0,3};
    mesh.indicesRange = {0,3};
    mesh.skinBonesRange = {0,2};
    MotionMeshVertexDef meshVertices[3];
    meshVertices[1].x = 12; meshVertices[1].u = 1;
    meshVertices[2].y = 12; meshVertices[2].v = 1;
    for (auto& vertex : meshVertices) vertex.boneIdx[0] = 1;
    const std::uint16_t meshIndices[] = {0,1,2};
    const char bitmapName[] = "textures.png";
    skinDoc.stringPool = {bitmapName,sizeof(bitmapName)-1};
    skinDoc.meshes = {&mesh,1};
    skinDoc.meshVertices = {meshVertices,3};
    skinDoc.meshIndices = {meshIndices,3};
    skinNodes[0].kind = MotionNodeKind::ImageMesh;
    MotionVectorExportOptions svgOptions;
    bool resolved = false;
    svgOptions.loadBitmap = [&](std::string_view uri) {
        resolved = uri == "textures.png";
        return MotionVectorBitmap{1,1,"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+jH1sAAAAASUVORK5CYII="};
    };
    const auto svgMesh = ExportMotionSvg(skinDoc,0,0,svgOptions);
    Check(resolved && svgMesh.ok && Has(svgMesh.text,"<image id=\"amob-bitmap-1\" width=\"1\" height=\"1\"") &&
        Has(svgMesh.text,"M0 0L1 0L0 1Z") &&
        Has(svgMesh.text,"50%{transform:matrix(12,0,0,12,10,0);}") &&
        Has(svgMesh.text,"steps(1,end)"), "SVG preserves source UV pixel dimensions and weighted bitmap midpoint");
    const auto noResolver = ExportMotionSvg(skinDoc,0,0);
    skinBoard.width = 32; skinBoard.height = 16;
    const auto lottieMesh = ExportMotionLottie(skinDoc,0,0,svgOptions);
    Check(!noResolver.ok && !noResolver.warnings.empty(), "Missing resolver is reported");
    Check(lottieMesh.ok && Has(lottieMesh.text,"\"ty\":2") &&
        Has(lottieMesh.text,"\"refId\":\"amob-mesh-comp-0\"") &&
        Has(lottieMesh.text,"\"ip\":1,\"op\":2") && Has(lottieMesh.text,"data:image/png;base64,"),
        "Lottie embeds portable raster frames with exact clip intervals");
    const auto frameId = lottieMesh.text.find("\"id\":\"amob-bitmap-1-1\"");
    const auto imageStart = frameId == std::string::npos ? frameId :
        lottieMesh.text.find("data:image/png;base64,",frameId);
    std::vector<std::uint8_t> frameBytes;
    if (imageStart != std::string::npos) {
        constexpr std::string_view alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        unsigned packed=0, bits=0;
        for (std::size_t j=imageStart+22;j<lottieMesh.text.size();++j) {
            const auto c=alphabet.find(lottieMesh.text[j]);
            if(c==std::string_view::npos) break;
            packed=(packed<<6)|static_cast<unsigned>(c);bits+=6;
            if(bits>=8){bits-=8;frameBytes.push_back(static_cast<std::uint8_t>(packed>>bits));}
        }
    }
    aero::DecodedImage bitmapFrame;
    Check(!frameBytes.empty() && aero::DecodePngFromMemory(frameBytes.data(),frameBytes.size(),bitmapFrame) &&
        bitmapFrame.width==12 && bitmapFrame.height==12 && bitmapFrame.rgbaPixels[3]==255 &&
        bitmapFrame.rgbaPixels.back()==0 && Has(lottieMesh.text,"\"p\":{\"a\":0,\"k\":[10,0,0]}"),
        "Lottie midpoint PNG decodes with correct clipped coverage and artboard placement");
    svgOptions.loadBitmap = [](std::string_view) { return MotionVectorBitmap{1,1,"https://example.test/image.png"}; };
    Check(!ExportMotionSvg(skinDoc,0,0,svgOptions).ok, "external URI from the bitmap resolver is rejected");
    return failures == 0 ? 0 : 1;
}
