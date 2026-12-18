namespace {
using namespace aero::motion;

struct SvgPoint { float x=0,y=0; };
struct SvgMatrix { float a=1,b=0,c=0,d=1,e=0,f=0;
    SvgPoint map(SvgPoint p) const {return {a*p.x+c*p.y+e,b*p.x+d*p.y+f};}
    SvgMatrix then(SvgMatrix r) const {auto p=map({r.e,r.f});return {a*r.a+c*r.b,b*r.a+d*r.b,a*r.c+c*r.d,b*r.c+d*r.d,p.x,p.y};}
};
struct SvgNumbers {const char* p;
    void skip(){while(*p && (std::isspace(static_cast<unsigned char>(*p))||*p==',')) ++p;}
    bool read(float& v) {skip();char* q=nullptr;v=std::strtof(p,&q);if(q==p || !std::isfinite(v) || std::fabs(v)>1e7f)return false;p=q;return true;}
};
using SvgAttrs=std::unordered_map<std::string,std::string>;
std::string SvgGet(const SvgAttrs& a,const char* key,std::string fallback={}) {
    const auto it=a.find(key);return it==a.end()?fallback:it->second;
}
float SvgValue(const SvgAttrs& a,const char* k,float fallback=0) {
    auto s=SvgGet(a,k); SvgNumbers n{s.c_str()};float v;
    return n.read(v)?v:fallback;
}
std::string SvgTrim(std::string s){
    const auto i=s.find_first_not_of(" \t\r\n");if(i==std::string::npos)return {};
    return s.substr(i,s.find_last_not_of(" \t\r\n")-i+1);
}
bool SvgColor(std::string s,std::uint32_t& v) {
    s=SvgTrim(std::move(s));
    if(s.empty()) return false;
    if(s[0]=='#'){
        const auto n=s.size()-1;
        if(n!=3&&n!=4&&n!=6&&n!=8)return false;
        std::uint32_t h=0;
        for(std::size_t i=1;i<s.size();++i){
            const char c=static_cast<char>(std::tolower(static_cast<unsigned char>(s[i])));
            const unsigned d=c>='0'&&c<='9'?unsigned(c-'0'):c>='a'&&c<='f'?unsigned(c-'a'+10):16u;
            if(d>=16)return false;
            h=(h<<4)|d;
        }
        if(n<=4){std::uint32_t full=0;for(std::size_t i=0;i<n;++i){auto d=(h>>((n-i-1)*4))&15u;full=(full<<8)|(17u*d);}h=full;}
        v=(n==4||n==8)?((h&255u)<<24)|(h>>8):0xff000000u|h;return true;
    }
    if(s.compare(0,4,"rgb(")==0||s.compare(0,5,"rgba(")==0){
        const bool alpha=s[3]=='a';SvgNumbers n{s.c_str()+(alpha?5:4)};std::uint32_t rgb=0;
        for(unsigned i=0;i<3;++i){float f;if(!n.read(f))return false;if(*n.p=='%'){++n.p;f*=2.55f;}rgb=(rgb<<8)|static_cast<unsigned>(std::lround(std::clamp(f,0.0f,255.0f)));}
        float opacity=1;if(alpha&&!n.read(opacity))return false;if(*n.p=='%')opacity/=100.0f;
        v=(static_cast<std::uint32_t>(std::lround(std::clamp(opacity,0.0f,1.0f)*255))<<24)|rgb;return true;
    }
    static const std::unordered_map<std::string,std::uint32_t> names{
        {"black",0xff000000},{"white",0xffffffff},{"red",0xffff0000},{"green",0xff008000},{"blue",0xff0000ff},
        {"transparent",0x00000000},{"yellow",0xffffff00},{"gray",0xff808080},{"grey",0xff808080},
        {"orange",0xffffa500},{"purple",0xff800080},{"pink",0xffffc0cb},{"lime",0xff00ff00},{"cyan",0xff00ffff},
        {"magenta",0xffff00ff},{"navy",0xff000080},{"teal",0xff008080}};
    auto it=names.find(s);if(it==names.end())return false;v=it->second;return true;
}

bool SvgTransform(const std::string& s,SvgMatrix& result){
    const char* p=s.c_str();constexpr float rad=0.01745329252f;
    while(*p){
        while(*p&&(std::isspace(static_cast<unsigned char>(*p))||*p==','))++p;
        if(!*p)break;
        const char* first=p;
        while(std::isalpha(static_cast<unsigned char>(*p)))++p;
        const std::string name(first,p);
        while(std::isspace(static_cast<unsigned char>(*p)))++p;
        if(*p!='(')return false;
        SvgNumbers n{++p};float v[6]{};unsigned count=0;
        while(count<6&&n.read(v[count]))++count;
        n.skip();if(*n.p!=')')return false;p=n.p+1;
        SvgMatrix m;
        if(name=="matrix"&&count==6)m={v[0],v[1],v[2],v[3],v[4],v[5]};
        else if(name=="translate"&&(count==1||count==2)){m.e=v[0];m.f=v[1];}
        else if(name=="scale"&&(count==1||count==2)){m.a=v[0];m.d=count==2?v[1]:v[0];}
        else if(name=="rotate"&&(count==1||count==3)){
            const float c=std::cos(v[0]*rad),t=std::sin(v[0]*rad);m={c,t,-t,c,0,0};
            if(count==3){m.e=v[1]-c*v[1]+t*v[2];m.f=v[2]-t*v[1]-c*v[2];}
        }else if(name=="skewX"&&count==1)m.c=std::tan(v[0]*rad);
        else if(name=="skewY"&&count==1)m.b=std::tan(v[0]*rad);
        else return false;
        result=result.then(m);
    }
    return true;
}
struct SvgContour {std::vector<MotionPathVertexDef> vertices;bool closed=false;};
void SvgAdd(SvgContour& c,SvgPoint p) {MotionPathVertexDef v{};v.x=p.x;v.y=p.y;c.vertices.push_back(v);}
void SvgCubic(SvgContour& c,SvgPoint a,SvgPoint b,SvgPoint p) {
    auto& old=c.vertices.back();old.vertexFlags|=4;old.outX=a.x-old.x;old.outY=a.y-old.y;
    SvgAdd(c,p);auto& v=c.vertices.back();v.vertexFlags|=4;v.inX=b.x-p.x;v.inY=b.y-p.y;
}
void SvgArc(SvgContour& contour,SvgPoint a,SvgPoint b,float rx0,float ry0,float angle,bool large,bool sweep){
    if(a.x==b.x&&a.y==b.y)return;
    double rx=std::fabs(rx0),ry=std::fabs(ry0);
    if(rx<1e-8||ry<1e-8){SvgAdd(contour,b);return;}
    constexpr double pi=3.14159265358979323846;
    const double sinphi=std::sin(angle*pi/180),cosphi=std::cos(angle*pi/180);
    const double dx=(a.x-b.x)*.5,dy=(a.y-b.y)*.5;
    const double x=cosphi*dx+sinphi*dy,y=-sinphi*dx+cosphi*dy;
    const double scale=x*x/(rx*rx)+y*y/(ry*ry);
    if(scale>1){rx*=std::sqrt(scale);ry*=std::sqrt(scale);}
    double cx=0,cy=0;
    const double u=x/rx,v=y/ry,den=u*u+v*v;
    if(den>0){
        const double coef=(large==sweep?-1:1)*std::sqrt(std::max(0.0,(1-den)/den));
        cx=coef*rx*v;cy=-coef*ry*u;
    }
    const double worldX=cosphi*cx-sinphi*cy+(a.x+b.x)*.5,worldY=sinphi*cx+cosphi*cy+(a.y+b.y)*.5;
    double start=std::atan2((y-cy)/ry,(x-cx)/rx);
    const double end=std::atan2((-y-cy)/ry,(-x-cx)/rx);
    double delta=end-start;
    if(!sweep&&delta>0)delta-=2*pi;
    if(sweep&&delta<0)delta+=2*pi;
    const int parts=std::max(1,static_cast<int>(std::ceil(std::fabs(delta)/(pi/2))));
    const double step=delta/parts;
    const auto map=[&](double p,double q){return SvgPoint{static_cast<float>(worldX+cosphi*rx*p-sinphi*ry*q),
        static_cast<float>(worldY+sinphi*rx*p+cosphi*ry*q)};};
    for(int i=0;i<parts;++i){
        const double t=start+step,k=4.0/3*std::tan(step/4);
        const double c=std::cos(start),s=std::sin(start),ct=std::cos(t),st=std::sin(t);
        SvgCubic(contour,map(c-k*s,s+k*c),map(ct+k*st,st-k*ct),i+1==parts?b:map(ct,st));
        start=t;
    }
}
bool SvgPath(const std::string& s,std::vector<SvgContour>& paths){
    SvgNumbers n{s.c_str()}; char cmd=0,prev=0; SvgPoint cur{},start{},control{};
    while(true) {
        n.skip(); if(!*n.p)break;
        if(std::isalpha(static_cast<unsigned char>(*n.p)))cmd=*n.p++;
        if(!cmd)return false;
        const auto upper=static_cast<char>(std::toupper(static_cast<unsigned char>(cmd)));
        const bool relative=cmd!=upper;
        auto pt=[&](SvgPoint& p){if(!n.read(p.x)||!n.read(p.y))return false;if(relative){p.x+=cur.x;p.y+=cur.y;}return true;};
        SvgPoint a,b,p;
        if(upper=='M'){
            if(!pt(p))return false;
            paths.emplace_back();cur=start=p;SvgAdd(paths.back(),p);cmd=relative?'l':'L';
        }else {
            if(paths.empty())return false;
            if(paths.back().closed&&upper!='Z'){paths.emplace_back();SvgAdd(paths.back(),cur);start=cur;}
            auto& path=paths.back();
            switch(upper) {
            case 'Z':path.closed=true;cur=start;cmd=0;break;
            case 'L':if(!pt(p))return false;SvgAdd(path,p);cur=p;break;
            case 'H': case 'V':{
                float x;if(!n.read(x))return false;
                if(upper=='H')cur.x=x+(relative?cur.x:0);
                else cur.y=x+(relative?cur.y:0);
                SvgAdd(path,cur);break;
            }
            case 'C':if(!pt(a)||!pt(b)||!pt(p))return false;SvgCubic(path,a,b,p);control=b;cur=p;break;
            case 'S':if(!pt(b)||!pt(p))return false;
                a=(prev=='C'||prev=='S')?SvgPoint{2*cur.x-control.x,2*cur.y-control.y}:cur;
                SvgCubic(path,a,b,p);control=b;cur=p;break;
            case 'A':{
                float rx,ry,angle;if(!n.read(rx)||!n.read(ry)||!n.read(angle))return false;
                const auto flag=[&](bool& value){n.skip();if(*n.p!='0'&&*n.p!='1')return false;value=*n.p++=='1';return true;};
                bool large=false,sweep=false;
                if(!flag(large)||!flag(sweep)||!pt(p))return false;
                SvgArc(path,cur,p,rx,ry,angle,large,sweep);cur=p;break;
            }
            case 'T': case 'Q':
                if(upper=='Q'){if(!pt(a))return false;}
                else a=(prev=='Q'||prev=='T')?SvgPoint{2*cur.x-control.x,2*cur.y-control.y}:cur;
                if(!pt(p))return false;
                SvgCubic(path,{(cur.x+2*a.x)/3,(cur.y+2*a.y)/3},{(p.x+2*a.x)/3,(p.y+2*a.y)/3},p);
                control=a;cur=p;break;
            default:return false;
            }
        }
        prev=upper;
    }
    return !paths.empty();
}
}

namespace {
#include "MotionSvgStyle.inl"
#include "MotionSvgText.inl"

struct SvgGradient{SvgAttrs attrs;std::vector<MotionPaintStopDef> stops;bool radial=false;};
struct SvgClipBinding { std::size_t source; bool evenOdd; MotionMaskMode mode=MotionMaskMode::Geometric; };
struct SvgShape{std::string tag;SvgAttrs attrs;SvgMatrix transform;float opacity=1;int line=0;bool clipOnly=false;std::vector<SvgClipBinding> clips;std::string text;bool maskSource=false;std::vector<std::pair<SvgAttrs,float>> maskLayers;std::size_t maskParent=static_cast<std::size_t>(-1);bool textGuide=false;std::size_t textGuideRef=static_cast<std::size_t>(-1);float textStartOffset=0.0f;bool textOffsetPercent=false;std::uint8_t textPathSide=0u;std::size_t groupParent=static_cast<std::size_t>(-1);float pivotX=0.0f;float pivotY=0.0f;};
struct SvgFrame{SvgAttrs attrs;SvgMatrix transform;float opacity=1;std::vector<SvgClipBinding> clips;std::size_t groupParent=static_cast<std::size_t>(-1);};
struct SvgImportResult{bool ok=false;unsigned shapes=0, skipped=0;std::vector<std::string> diagnostics;};

SvgImportResult CompileStudioSvg(const std::string& text,std::string_view artboardName,std::vector<std::uint8_t>& bytes,aero::FontAtlas* fonts=nullptr){
    SvgImportResult res;
    const auto warn=[&](int line,std::string s){
        if(res.diagnostics.size()<100)res.diagnostics.push_back("SVG line "+std::to_string(line)+": "+s);
    };
    if(text.find("<!DOCTYPE")!=std::string::npos || text.find("<!ENTITY")!=std::string::npos){
        warn(1,"DOCTYPE and entities are not permitted.");return res;
    }
    const bool bom=text.size()>=3 && text.compare(0,3,"\xef\xbb\xbf")==0;
    aero::XmlPullLexer lexer(std::string_view(text).substr(bom?3:0));
    std::vector<SvgElement> elements;
    std::vector<std::size_t> stack;
    for(;;){
        auto token=lexer.Next();
        if(token.kind==aero::XmlTokenKind::EndOfFile)break;
        if(token.kind==aero::XmlTokenKind::Error){warn(token.line,token.text);return res;}
        if(token.kind==aero::XmlTokenKind::EndElement){
            if(stack.empty()||elements[stack.back()].tag!=token.localName){warn(token.line,"Mismatched closing SVG tag.");return res;}
            stack.pop_back();continue;
        }
        if(token.kind==aero::XmlTokenKind::Text||token.kind==aero::XmlTokenKind::CData){
            if(!stack.empty()){
                auto& element=elements[stack.back()];
                if(element.tag=="style")element.content+=token.text;
                else if(element.tag=="text"||element.tag=="tspan"||element.tag=="textPath")
                    element.textParts.push_back({std::move(token.text)});
            }
            continue;
        }
        if(token.kind==aero::XmlTokenKind::ProcessingInstruction&&token.rawName=="xml-stylesheet"){
            warn(token.line,"External stylesheets are not loaded.");continue;
        }
        if(token.kind!=aero::XmlTokenKind::StartElement)continue;
        if(stack.size()>=128||elements.size()>=100000){warn(token.line,"SVG element or nesting limit exceeded.");return res;}
        if(stack.empty()&&(!elements.empty()||token.localName!="svg")){
            warn(token.line,"Expected one SVG root.");return res;
        }
        SvgElement el;
        el.tag=token.localName;el.line=token.line;
        el.foreign=!token.namespaceUri.empty()&&token.namespaceUri!="http://www.w3.org/2000/svg";
        for(const auto& a:token.attributes)
            if(a.rawName=="xml:space")el.attrs[a.rawName]=a.value;
            else if(!a.isXmlns&&(a.prefix.empty()||a.namespaceUri=="http://www.w3.org/1999/xlink"))
                if(a.prefix.empty()||!el.attrs.count(a.localName))el.attrs[a.localName]=a.value;
        const auto id=elements.size();
        if(!stack.empty()){
            auto& parent=elements[stack.back()];
            parent.children.push_back(id);
            if(parent.tag=="text"||parent.tag=="tspan"||parent.tag=="textPath")parent.textParts.push_back({{},id});
        }
        elements.push_back(std::move(el));
        if(!token.isEmptyElement)stack.push_back(id);
    }
    if(elements.empty()||!stack.empty()||elements.front().foreign){warn(1,"Incomplete SVG document or invalid SVG namespace.");return res;}
    std::vector<SvgCssRule> rules;
    std::unordered_map<std::string,std::size_t> ids;
    constexpr std::size_t ambiguousId=static_cast<std::size_t>(-1);
    for(std::size_t i=0;i<elements.size();++i){
        const auto& e=elements[i];
        if(e.foreign)continue;
        const auto id=SvgGet(e.attrs,"id");
        if(!id.empty()){
            auto item=ids.emplace(id,i);
            if(!item.second){item.first->second=ambiguousId;warn(e.line,"Duplicate SVG id '"+id.substr(0,60)+"'; references to it are ignored.");}
        }
        if(e.tag=="style"){
            const auto type=SvgGet(e.attrs,"type","text/css");
            if(type=="text/css"&&SvgGet(e.attrs,"media").empty())SvgCssParse(e.content,e.line,rules,warn);
            else warn(e.line,"Unsupported stylesheet type or media condition; stylesheet ignored.");
        }
    }
    std::unordered_map<std::string,SvgGradient> gradients;
    for(const auto& [id,index]:ids){
        if(index==ambiguousId)continue;
        const auto& e=elements[index];
        if(e.tag!="linearGradient"&&e.tag!="radialGradient")continue;
        const auto own=SvgCascade(e,rules,warn);
        auto& g=gradients.emplace(id,SvgGradient{own,{},e.tag=="radialGradient"}).first->second;
        if(own.count("href")||own.count("spreadMethod")||own.count("fx")||own.count("fy"))
            warn(e.line,"Gradient inheritance, alternate spreads, or radial focal points are not imported.");
        for(const auto child:e.children){
            const auto& stop=elements[child];
            if(stop.foreign||stop.tag!="stop")continue;
            auto st=SvgCascade(stop,rules,warn);
            float position=SvgValue(st,"offset");
            if(SvgGet(st,"offset").find('%')!=std::string::npos)position/=100.0f;
            std::uint32_t color=0xff000000u;
            auto paint=SvgGet(st,"stop-color","black");
            if(paint=="currentColor")paint=SvgGet(st,"color",SvgGet(own,"color","black"));
            if(!SvgColor(paint,color))warn(stop.line,"Unsupported stop color; black used.");
            const auto alpha=static_cast<std::uint32_t>(std::lround(float(color>>24)*std::clamp(SvgValue(st,"stop-opacity",1),0.0f,1.0f)));
            MotionPaintStopDef def{};def.position=std::clamp(position,g.stops.empty()?0.0f:g.stops.back().position,1.0f);
            def.argb=(color&0xffffffu)|(alpha<<24);g.stops.push_back(def);
        }
    }
    const auto rootAttrs=SvgCascade(elements.front(),rules,warn);
    float w=SvgValue(rootAttrs,"width"),h=SvgValue(rootAttrs,"height");
    SvgFrame initial;
    initial.transform=SvgViewBox(rootAttrs,w,h);
    if(w<=0)w=300;
    if(h<=0)h=150;
    std::vector<SvgShape> shapes;
    std::vector<std::size_t> useStack;
    std::size_t visited=0, expansionBytes=0;
    bool budgetHit=false;
    const auto feature=[&](const SvgAttrs& a,const char* name){
        const auto value=SvgGet(a,name);
        return !value.empty()&&value!="none";
    };
    const auto boundedAdd=[&](SvgShape shape){
        if(shapes.size()>=50000){budgetHit=true;return;}
        const auto reserve=[&](std::size_t size){
            constexpr std::size_t limit=32u*1024u*1024u;
            if(size>limit-expansionBytes){budgetHit=true;return false;}
            expansionBytes+=size;
            return true;
        };
        const auto reserveAttrs=[&](const SvgAttrs& attrs){
            for(const auto& kv:attrs)if(!reserve(kv.first.size())||!reserve(kv.second.size()))return false;
            return true;
        };
        if(!reserve(shape.text.size())||!reserveAttrs(shape.attrs))return;
        for(const auto& layer:shape.maskLayers)if(!reserveAttrs(layer.first))return;
        shapes.push_back(std::move(shape));
    };
    const auto addClip=[&](SvgFrame& f,const std::string& id,int line){
        if(f.clips.size()>=64u){warn(line,"SVG clip expansion limit exceeded; inner clip ignored.");return;}
        const auto it=ids.find(id);
        if(id.empty()||it==ids.end()||it->second==ambiguousId||elements[it->second].tag!="clipPath"){
            warn(line,"Expected an unambiguous local clipPath reference; clipping omitted.");return;
        }
        const auto& clip=elements[it->second];
        const auto attrs=SvgCascade(clip,rules,warn);
        if(SvgGet(attrs,"clipPathUnits","userSpaceOnUse")!="userSpaceOnUse"||feature(attrs,"clip-path")||
           clip.children.size()!=1u){
            warn(line,"Only a single-shape userSpaceOnUse clipPath without its own clipping is supported.");return;
        }
        const auto& geom=elements[clip.children.front()];
        auto ga=SvgCascade(geom,rules,warn);
        SvgMatrix ct,gt;
        if(geom.foreign||!SvgIsShape(geom.tag)||geom.tag=="line"||feature(ga,"clip-path")||
           !SvgTransform(SvgGet(attrs,"transform"),ct)||!SvgTransform(SvgGet(ga,"transform"),gt)){
            warn(line,"Unsupported clipPath geometry or transform; clipping omitted.");return;
        }
        ga["id"]="Clip: "+id;
        const bool evenOdd=SvgGet(ga,"clip-rule",SvgGet(attrs,"clip-rule"))=="evenodd";
        f.clips.push_back({shapes.size(),evenOdd});
        boundedAdd({geom.tag,std::move(ga),f.transform.then(ct).then(gt),1.0f,line,true,{}});
    };
    std::vector<std::size_t> maskStack;
    const auto addMask=[&](SvgFrame& f,const std::string& id,int line,auto& self)->void {
        if(budgetHit||++visited>150000u){budgetHit=true;return;}
        const auto unsupported=[&] {
            warn(line,"SVG alpha/luminance mask requires supported filled geometry, local paints and an explicit userSpaceOnUse region; artwork imported without this mask.");
        };
        const auto it=ids.find(id);
        if(id.empty()||it==ids.end()||it->second==ambiguousId||f.clips.size()>62u) { unsupported(); return; }
        if(maskStack.size()>=4u||std::find(maskStack.begin(),maskStack.end(),it->second)!=maskStack.end()){
            warn(line,"Cyclic or too-deep SVG mask-source reference; artwork imported without this mask.");
            return;
        }
        struct RollbackMaskShapes {
            std::vector<SvgShape>& shapes;
            std::size_t start;
            bool keep=false;
            ~RollbackMaskShapes(){if(!keep)shapes.resize(start);}
        } rollback{shapes,shapes.size()};
        maskStack.push_back(it->second);
        struct MaskStackPop { std::vector<std::size_t>& stack; ~MaskStackPop(){stack.pop_back();} } pop{maskStack};
        const auto& mask=elements[it->second];
        if(mask.tag!="mask"||mask.children.empty()||mask.children.size()>32u) { unsupported(); return; }
        const auto ma=SvgCascade(mask,rules,warn);
        const auto mode=SvgGet(ma,"mask-type","luminance");
        if((mode!="alpha"&&mode!="luminance")||SvgGet(ma,"maskUnits")!="userSpaceOnUse"||
           SvgGet(ma,"maskContentUnits","userSpaceOnUse")!="userSpaceOnUse"||
           feature(ma,"filter")||feature(ma,"clip-path")||feature(ma,"mask")||
           feature(ma,"transform")||SvgGet(ma,"display")=="none"||
           SvgGet(ma,"visibility")=="hidden"||SvgGet(ma,"visibility")=="collapse") { unsupported(); return; }
        const auto localValue=[&](const char* key,float& value) {
            const std::string raw=SvgGet(ma,key);
            SvgNumbers number{raw.c_str()};
            return number.read(value)&&std::isfinite(value)&&
                (SvgTrim(number.p).empty()||SvgTrim(number.p)=="px");
        };
        float x=0,y=0,wMask=0,hMask=0;
        if(!localValue("x",x)||!localValue("y",y)||!localValue("width",wMask)||
           !localValue("height",hMask)||wMask<=0||hMask<=0) { unsupported(); return; }
        const auto& geom=elements[mask.children.front()];
        const float groupOpacity=std::clamp(SvgValue(ma,"opacity",1),0.0f,1.0f);
        if(mask.children.size()>1u&&groupOpacity!=1.0f) { unsupported(); return; }
        std::vector<std::pair<SvgAttrs,float>> layers;
        SvgMatrix gt;
        unsigned gradientLayers=0;
        bool grouped=false;
        std::vector<SvgShape> contours;
        for(const auto child:mask.children) {
            const auto& item=elements[child];
            auto attrs=SvgCascade(item,rules,warn);
            for(const char* key:{"fill","stroke","color","fill-opacity","fill-rule","visibility"})
                if(attrs.count(key)==0u&&ma.count(key)!=0u)attrs.emplace(key,ma.at(key));
            auto paint=SvgGet(attrs,"fill","black");
            if(paint=="currentColor")paint=SvgGet(attrs,"color","black");
            std::uint32_t argb=0;
            const auto gradient=gradients.find(SvgLocalUrl(paint));
            bool validGradient=gradient!=gradients.end()&&!gradient->second.stops.empty();
            if(validGradient) {
                const auto& ga=gradient->second.attrs;
                SvgMatrix transform;
                validGradient=!feature(ga,"href")&&!feature(ga,"fx")&&!feature(ga,"fy")&&
                    SvgGet(ga,"spreadMethod","pad")=="pad"&&
                    SvgTransform(SvgGet(ga,"gradientTransform"),transform);
                if(validGradient&&++gradientLayers>1u)grouped=true;
            }
            SvgMatrix transform;
            if(item.foreign||!SvgIsShape(item.tag)||item.tag=="line"||item.tag=="polyline"||
               !item.children.empty()||(!SvgColor(paint,argb)&&!validGradient)||feature(attrs,"stroke")||
               feature(attrs,"filter")||feature(attrs,"clip-path")||
               feature(attrs,"mix-blend-mode")||SvgGet(attrs,"display")=="none"||
               SvgGet(attrs,"visibility")=="hidden"||SvgGet(attrs,"visibility")=="collapse"||
               !SvgTransform(SvgGet(attrs,"transform"),transform)) {
                unsupported(); return;
            }
            if(layers.empty()) {
                gt=transform;
            } else {
                const auto& first=layers.front().first;
                for(const char* key:{"d","points","x","y","width","height","rx","ry",
                                     "cx","cy","r","transform","fill-rule"}) {
                    if(SvgGet(attrs,key)!=SvgGet(first,key))grouped=true;
                }
            }
            const float opacity=groupOpacity*std::clamp(SvgValue(attrs,"opacity",1),0.0f,1.0f);
            grouped=grouped||item.tag!=geom.tag;
            const auto placed=f.transform.then(transform);
            std::vector<SvgClipBinding> sourceClips;
            if(feature(attrs,"mask")){
                SvgFrame sourceFrame{};
                sourceFrame.transform=placed;
                self(sourceFrame,SvgLocalUrl(SvgGet(attrs,"mask")),item.line,self);
                if(sourceFrame.clips.empty()){unsupported();return;}
                sourceClips=std::move(sourceFrame.clips);
                grouped=true;
            }
            contours.push_back({item.tag,attrs,placed,1.0f,line,true,std::move(sourceClips),std::string{},true,{{attrs,opacity}}});
            layers.emplace_back(std::move(attrs),opacity);
        }
        auto ga=layers.front().first;
        // SVG mask region is a separate hard boundary in the target's user space.
        SvgAttrs rect{{"id","Mask region: "+id},{"x",std::to_string(x)},{"y",std::to_string(y)},
            {"width",std::to_string(wMask)},{"height",std::to_string(hMask)}};
        f.clips.push_back({shapes.size(),false});
        boundedAdd({"rect",std::move(rect),f.transform,1.0f,line,true,{}});
        const bool eo=SvgGet(ga,"fill-rule")=="evenodd";
        ga["id"]="Mask: "+id;
        f.clips.push_back({shapes.size(),eo,mode=="alpha"?MotionMaskMode::Alpha:MotionMaskMode::Luminance});
        if(grouped) {
            const auto parent=shapes.size();
            boundedAdd({"@mask-group",{{"id","Mask: "+id}},SvgMatrix{},1.0f,line,true,{}});
            for(auto& contour:contours){
                contour.maskParent=parent;
                boundedAdd(std::move(contour));
            }
        } else {
            boundedAdd({geom.tag,std::move(ga),f.transform.then(gt),1.0f,line,true,{},std::string{},true,std::move(layers)});
        }
        rollback.keep=true;
    };
    auto visit=[&](std::size_t index,SvgFrame f,unsigned depth,bool instance,const std::string& alias,auto& self)->void{
        if(budgetHit)return;
        if(++visited>150000){budgetHit=true;return;}
        const auto& e=elements[index];
        const auto& tag=e.tag;
        if(depth>=128){warn(e.line,"Expanded SVG nesting limit reached; subtree skipped.");++res.skipped;return;}
        if(e.foreign){warn(e.line,"Foreign SVG namespace element ignored.");++res.skipped;return;}
        if(tag=="defs"||tag=="style"||tag=="linearGradient"||tag=="radialGradient"||tag=="clipPath"||
           tag=="mask"||tag=="title"||tag=="desc"||tag=="metadata"||(!instance&&tag=="symbol"))return;
        auto own=index==0?rootAttrs:SvgCascade(e,rules,warn);
        if(SvgGet(own,"display")=="none")return;
        for(const char* k:{"fill","stroke","fill-opacity","stroke-opacity","stroke-width","fill-rule",
                           "stroke-linecap","stroke-linejoin","color","visibility","mix-blend-mode","font-family","font-size",
                           "font-weight","font-style","text-anchor","xml:space","white-space","letter-spacing",
                           "word-spacing","dominant-baseline","alignment-baseline","baseline-shift","text-decoration",
                           "writing-mode"}){
            const auto it=own.find(k);
            if(it!=own.end()&&it->second!="inherit")f.attrs[k]=it->second;
        }
        f.opacity*=std::clamp(SvgValue(own,"opacity",1),0.0f,1.0f);
        SvgMatrix transform;
        if(!SvgTransform(SvgGet(own,"transform"),transform)){
            warn(e.line,"Invalid or unsupported transform; subtree skipped.");++res.skipped;return;
        }
        f.transform=f.transform.then(transform);
        if(feature(own,"mask")) {
            if(tag=="g"||tag=="svg"||tag=="use"||tag=="symbol")
                warn(e.line,"SVG group masking is applied per imported draw; overlapping artwork can differ.");
            addMask(f,SvgLocalUrl(SvgGet(own,"mask")),e.line,addMask);
        }
        for(const char* prop:{"filter","stroke-dasharray","stroke-dashoffset","stroke-miterlimit","vector-effect"})
            if(feature(own,prop))warn(e.line,std::string("Unsupported SVG ")+prop+"; ignored.");
        if(feature(own,"clip-path"))addClip(f,SvgLocalUrl(SvgGet(own,"clip-path")),e.line);
        if(tag=="text"){
            auto logical=own;
            if(!logical.count("id"))
                logical["id"]="Text "+std::to_string(shapes.size()+1u);

            std::size_t textPath=SvgTextPart::kLiteral;
            bool otherContent=false;
            for(const auto& part:e.textParts){
                if(part.child==SvgTextPart::kLiteral){otherContent|=!SvgTrim(part.text).empty();continue;}
                const auto& child=elements[part.child];
                if(child.tag=="title"||child.tag=="desc")continue;
                if(child.tag=="textPath"&&textPath==SvgTextPart::kLiteral)textPath=part.child;
                else otherContent=true;
            }
            if(textPath!=SvgTextPart::kLiteral&&!otherContent){
                const auto& linked=elements[textPath];
                auto pathOwn=SvgCascade(linked,rules,warn);
                auto href=SvgTrim(SvgGet(pathOwn,"href"));
                const auto link=href.size()>1u&&href.front()=='#'?ids.find(href.substr(1)):ids.end();
                if(link==ids.end()||link->second==ambiguousId||elements[link->second].tag!="path"){
                    warn(linked.line,"SVG textPath requires a unique local path href; path text skipped.");
                    ++res.skipped;return;
                }
                const auto& source=elements[link->second];
                auto pathAttrs=SvgCascade(source,rules,warn);
                SvgMatrix pathTransform;
                const float policyScale=std::hypot(f.transform.a,f.transform.b);
                if(!SvgTransform(SvgGet(pathAttrs,"transform"),pathTransform)||policyScale<1e-6f||
                    std::fabs(std::hypot(f.transform.c,f.transform.d)-policyScale)>policyScale*1e-4f||
                    f.transform.a*f.transform.d-f.transform.b*f.transform.c<=0.0f){
                    warn(linked.line,"Unsupported SVG textPath transform; path text skipped.");++res.skipped;return;
                }
                const auto offsetText=SvgTrim(SvgGet(pathOwn,"startOffset","0"));
                SvgNumbers offsetNum{offsetText.c_str()};float offset=0.0f;
                if(!offsetNum.read(offset)||(*offsetNum.p&&std::string_view(offsetNum.p)!="%"&&std::string_view(offsetNum.p)!="px")){
                    warn(linked.line,"Unsupported SVG textPath startOffset; zero used.");offset=0.0f;
                }
                const bool relative=std::string_view(offsetNum.p)=="%";
                if(relative)offset/=100.0f;
                const auto pathSide=SvgGet(pathOwn,"side","left");
                if(pathSide!="left"&&pathSide!="right")
                    warn(linked.line,"Unsupported SVG textPath side; left side used.");
                for(const char* prop:{"method","spacing","textLength","lengthAdjust","x","y","dx","dy","rotate"})
                    if(pathOwn.count(prop)||own.count(prop))
                        warn(linked.line,std::string("SVG textPath ")+prop+" variations not mapped; default path flow used.");
                if(pathAttrs.count("pathLength"))
                    warn(linked.line,"SVG textPath pathLength calibration omitted; geometry's measured length used.");
                if(SvgGet(pathOwn,"display")=="none")return;
                pathOwn["id"]=SvgGet(pathOwn,"id",logical["id"]);
                for(const auto& prop:pathOwn)
                    if(SvgTextStyleProperty(prop.first)&&prop.second!="inherit")f.attrs[prop.first]=prop.second;
                for(const char* key:{"x","y","dx","dy","rotate"})pathOwn.erase(key);
                const float opacity=f.opacity*std::clamp(SvgValue(pathOwn,"opacity",1.0f),0.0f,1.0f);
                const auto pathRuns=SvgEditableTextRuns(textPath,elements,pathOwn,std::move(f.attrs),opacity,rules,nullptr,warn);
                if(pathRuns.empty()){++res.skipped;return;}
                std::string content;
                for(const auto& run:pathRuns)content+=run.text;
                if(pathRuns.size()>1u)warn(linked.line,"Positioned SVG textPath spans retained in a single editable run.");
                const auto guideIndex=shapes.size();
                pathAttrs["id"]="Text guide: "+href.substr(1);
                SvgShape guide{"path",std::move(pathAttrs),f.transform.then(pathTransform),1.0f,source.line,true};
                guide.textGuide=true;
                boundedAdd(std::move(guide));
                auto attrs=pathRuns.front().attrs;
                attrs["id"]=alias.empty()?pathRuns.front().nodeName:alias+" / "+pathRuns.front().nodeName;
                SvgShape positioned{"text",std::move(attrs),f.transform,pathRuns.front().opacity,linked.line,false,f.clips,std::move(content)};
                positioned.textGuideRef=guideIndex;
                positioned.textStartOffset=offset;
                positioned.textOffsetPercent=relative;
                positioned.textPathSide=pathSide=="right"?1u:0u;
                boundedAdd(std::move(positioned));
                return;
            }
            if(textPath!=SvgTextPart::kLiteral)
                warn(e.line,"Mixed straight and path SVG text layout is not supported; path portion omitted.");

            const auto runs=SvgEditableTextRuns(index,elements,logical,std::move(f.attrs),f.opacity,rules,fonts,warn);
            for(auto run:runs){
                if(budgetHit)break;
                auto name=std::move(run.nodeName);
                if(!alias.empty())name=alias+" / "+name;
                run.attrs["id"]=std::move(name);
                const auto runTransform=f.transform.then({1,0,0,1,run.x,run.y});
                SvgShape txtShape{tag,std::move(run.attrs),runTransform,run.opacity,run.line,false,f.clips,std::move(run.text)};
                txtShape.groupParent=f.groupParent;
                boundedAdd(std::move(txtShape));
            }
            if(runs.empty()&&!e.textParts.empty())++res.skipped;
            return;
        }
        if(SvgIsShape(tag)){
            if(SvgGet(f.attrs,"visibility")=="hidden"||SvgGet(f.attrs,"visibility")=="collapse")return;
            for(auto& kv:own)if(!f.attrs.count(kv.first))f.attrs.emplace(kv);
            if(!alias.empty())f.attrs["id"]=alias+" / "+SvgGet(f.attrs,"id",tag);
            SvgShape sh{tag,std::move(f.attrs),f.transform,f.opacity,e.line,false,std::move(f.clips)};
            sh.groupParent=f.groupParent;
            boundedAdd(std::move(sh));
            return;
        }
        if(tag=="use"){
            const auto href=SvgGet(own,"href");
            if(href.size()<2||href.front()!='#'){warn(e.line,"Only local <use href=\"#id\"> is supported; external or empty reference skipped.");++res.skipped;return;}
            const auto it=ids.find(href.substr(1));
            if(it==ids.end()||it->second==ambiguousId){warn(e.line,"Missing or ambiguous <use> target "+href.substr(0,80)+".");++res.skipped;return;}
            const auto next=it->second;
            if(std::find(useStack.begin(),useStack.end(),next)!=useStack.end()||useStack.size()>=32){
                warn(e.line,"Cyclic or excessively deep <use> reference skipped.");++res.skipped;return;
            }
            f.transform=f.transform.then({1,0,0,1,SvgValue(own,"x"),SvgValue(own,"y")});
            const auto& target=elements[next];
            if(target.tag=="symbol"||target.tag=="svg"){
                auto viewport=target.attrs;
                if(own.count("width"))viewport["width"]=own.at("width");
                if(own.count("height"))viewport["height"]=own.at("height");
                float vw=SvgValue(viewport,"width",w),vh=SvgValue(viewport,"height",h);
                const auto vb=SvgViewBox(viewport,vw,vh);
                if(vw<=0||vh<=0)return;
                if(SvgGet(viewport,"overflow")!="visible"&&f.clips.size()<64u){
                    const auto toString=[](float v){return std::to_string(v);};
                    SvgAttrs rect{{"width",toString(vw)},{"height",toString(vh)},{"id","Symbol viewport"}};
                    f.clips.push_back({shapes.size(),false});
                    boundedAdd({"rect",std::move(rect),f.transform,1.0f,e.line,true,{}});
                }else if(f.clips.size()>=64u)warn(e.line,"Nested symbol viewport clip depth exceeded.");
                f.transform=f.transform.then(vb);
            }
            useStack.push_back(next);
            const auto label=SvgGet(own,"id","Use "+std::to_string(e.line)).substr(0,80);
            self(next,std::move(f),depth+1u,true,alias.empty()?label:alias+" / "+label,self);
            useStack.pop_back();
            return;
        }
        if(tag=="g"||tag=="symbol"||(tag=="svg"&&(index==0||instance))){
            const auto rigId=SvgGet(own,"id");
            const auto pivotStr=SvgGet(own,"data-pivot");
            if(tag=="g"&&!rigId.empty()&&!pivotStr.empty()){
                SvgNumbers pn{pivotStr.c_str()};
                float px=0.0f,py=0.0f;
                if(pn.read(px)&&pn.read(py)){
                    const SvgPoint wp=f.transform.map({px,py});
                    const float ownOp=std::clamp(SvgValue(own,"opacity",1.0f),0.0f,1.0f);
                    const std::size_t rigIdx=shapes.size();
                    SvgShape rig{};
                    rig.tag="@rig-group";
                    rig.attrs["id"]=alias.empty()?rigId:(alias+" / "+rigId);
                    if(const auto bm=SvgGet(own,"mix-blend-mode");!bm.empty())rig.attrs["mix-blend-mode"]=bm;
                    rig.opacity=ownOp;
                    rig.line=e.line;
                    rig.clipOnly=true;
                    rig.groupParent=f.groupParent;
                    rig.pivotX=wp.x;
                    rig.pivotY=wp.y;
                    boundedAdd(std::move(rig));
                    SvgFrame childF=f;
                    if(ownOp>1e-4f&&ownOp<1.0f)childF.opacity=std::clamp(childF.opacity/ownOp,0.0f,1.0f);
                    childF.transform.e-=wp.x;
                    childF.transform.f-=wp.y;
                    childF.groupParent=rigIdx;
                    for(const auto child:e.children)self(child,childF,depth+1u,false,alias,self);
                    return;
                }
            }
            if(e.children.size()>1&&SvgValue(own,"opacity",1)<1)
                warn(e.line,"Group opacity is applied per imported shape; overlapping shapes may differ.");
            for(const auto child:e.children)self(child,f,depth+1u,false,alias,self);
        }else{
            if(tag=="text"||tag=="tspan"||tag=="textPath")
                warn(e.line,"Unsupported standalone SVG text span or textPath; element skipped.");
            else warn(e.line,"Unsupported <"+tag+">; subtree skipped.");
            ++res.skipped;
        }
    };
    visit(0,initial,0,false,{},visit);
    if(budgetHit){warn(1,"Expanded SVG work limit reached; import stopped.");return res;}
    MotionDocumentBuilder b;
    MotionNodeDef group{};group.name=b.InternString(artboardName);b.nodes.push_back(group);
    std::vector<std::uint32_t> render;
    std::vector<std::uint32_t> shapeNode(shapes.size(),kMotionInvalidIndex);
    auto svgBlendMode = [&](const SvgAttrs& attrs) -> std::uint8_t {
        const auto m = SvgGet(attrs, "mix-blend-mode");
        if (m == "multiply") return 1u;
        if (m == "screen") return 2u;
        if (m == "plus-lighter" || m == "lighter" || m == "additive") return 3u;
        return 0u;
    };
    for(std::size_t si=0;si<shapes.size();++si){
        const auto& s=shapes[si];
        const auto& a=s.attrs;const auto& t=s.transform;
        if(s.tag=="@rig-group"){
            MotionNodeDef rigGroup{};rigGroup.kind=MotionNodeKind::Group;
            rigGroup.parentNodeIdx=s.groupParent<si&&shapeNode[s.groupParent]!=kMotionInvalidIndex?shapeNode[s.groupParent]:0u;
            rigGroup.name=b.InternString(SvgGet(a,"id"));
            rigGroup.x=s.pivotX;rigGroup.y=s.pivotY;
            rigGroup.opacity=s.opacity;
            rigGroup.blendMode=svgBlendMode(a);
            shapeNode[si]=static_cast<std::uint32_t>(b.nodes.size());
            b.nodes.push_back(rigGroup);
            continue;
        }
        if(s.tag=="@mask-group"){
            MotionNodeDef maskGroup{};maskGroup.kind=MotionNodeKind::Group;maskGroup.parentNodeIdx=0;
            maskGroup.name=b.InternString(SvgGet(a,"id"));
            shapeNode[si]=static_cast<std::uint32_t>(b.nodes.size());
            b.nodes.push_back(maskGroup);
            continue;
        }
        if(!s.clipOnly){
            const bool gradientMask=std::any_of(s.clips.begin(),s.clips.end(),[&](const SvgClipBinding& ref){
                if(ref.mode==MotionMaskMode::Geometric||ref.source>=si)return false;
                const auto& layers=shapes[ref.source].maskLayers;
                return std::any_of(layers.begin(),layers.end(),[&](const auto& layer){
                    return !SvgLocalUrl(SvgGet(layer.first,"fill")).empty();
                });
            });
            if(gradientMask){
                if(s.tag=="text")warn(s.line,"Text is retained for editing/export but not drawn under a gradient mask in Motion preview.");
                if(!SvgLocalUrl(SvgGet(a,"fill")).empty()||!SvgLocalUrl(SvgGet(a,"stroke")).empty())
                    warn(s.line,"Gradient target paint is retained for editing/export but not drawn under a gradient mask in Motion preview.");
                if(SvgGet(a,"fill","black")!="none"&&feature(a,"stroke"))
                    warn(s.line,"Gradient mask strength applies to fill and stroke separately; overlap can differ from SVG.");
            }
        }
        if(s.tag=="text"){
            auto color=SvgGet(a,"fill","black");
            if(color=="none")continue;
            if(color=="currentColor")color=SvgGet(a,"color","black");
            MotionTextDef textDef{};
            if(!SvgColor(color,textDef.argb)){warn(s.line,"Only a solid fill is supported on editable SVG text; element skipped.");++res.skipped;continue;}
            for(const char* prop:{"stroke","letter-spacing","word-spacing","dominant-baseline","alignment-baseline",
                                  "baseline-shift","text-decoration","writing-mode","textLength","lengthAdjust","rotate"})
                if(feature(a,prop))warn(s.line,std::string("Unsupported SVG text ")+prop+"; ignored.");
            const auto weight=SvgGet(a,"font-weight","normal");
            if(weight=="bold")textDef.fontWeight=700u;
            else if(weight!="normal"){
                SvgNumbers num{weight.c_str()};float value;
                if(num.read(value)&&!*num.p&&value>=1&&value<=1000)textDef.fontWeight=static_cast<std::uint16_t>(value);
                else warn(s.line,"Unsupported SVG font weight; normal used.");
            }
            const auto fontStyle=SvgGet(a,"font-style");
            textDef.italic=fontStyle=="italic"||fontStyle=="oblique"?1u:0u;
            const auto anchor=SvgGet(a,"text-anchor","start");
            textDef.anchor=anchor=="middle"?1u:anchor=="end"?2u:0u;
            const auto number=[&](const char* key,float fallback){
                const auto raw=SvgTrim(SvgGet(a,key));
                if(raw.empty())return fallback;
                SvgNumbers num{raw.c_str()};float value;
                if(!num.read(value)){warn(s.line,std::string("Unsupported SVG text ")+key+"; default used.");return fallback;}
                if(*num.p&&std::string_view(num.p)!="px"){
                    warn(s.line,std::string("Only single unitless or px values are supported for SVG text ")+key+".");
                    return fallback;
                }
                return value;
            };
            textDef.fontSize=number("font-size",16.0f);
            if(textDef.fontSize<0.1f||textDef.fontSize>4096.0f){
                warn(s.line,"SVG text font size is outside supported range; element skipped.");++res.skipped;continue;
            }
            auto family=SvgTrim(SvgGet(a,"font-family"));
            const auto comma=family.find(',');
            if(comma!=std::string::npos)family=SvgTrim(family.substr(0,comma));
            if(family.size()>=2u&&(family.front()=='\''||family.front()=='"')&&family.front()==family.back())
                family=family.substr(1,family.size()-2u);
            const float sx=std::hypot(t.a,t.b);
            const float sy=sx>1e-6f?(t.a*t.d-t.b*t.c)/sx:0.0f;
            if(sx<1e-6f||std::fabs(sy)<1e-6f||!std::isfinite(sx)||!std::isfinite(sy)||
                std::fabs(t.a*t.c+t.b*t.d)>1e-4f*sx*std::hypot(t.c,t.d)){
                warn(s.line,"Sheared, degenerate or excessive SVG text transform; element skipped.");++res.skipped;continue;
            }
            const auto xy=t.map({number("x",0.0f)+number("dx",0.0f),number("y",0.0f)+number("dy",0.0f)});
            if(!std::isfinite(xy.x)||!std::isfinite(xy.y)){warn(s.line,"Excessive SVG text position; element skipped.");++res.skipped;continue;}
            MotionNodeDef node{};
            node.kind=MotionNodeKind::Shape;
            node.parentNodeIdx=s.groupParent<si&&shapeNode[s.groupParent]!=kMotionInvalidIndex?shapeNode[s.groupParent]:0u;
            node.blendMode=svgBlendMode(a);
            node.name=b.InternString(SvgGet(a,"id","Text "+std::to_string(res.shapes+1)));
            node.x=xy.x;node.y=xy.y;node.rotationRad=std::atan2(t.b,t.a);node.scaleX=sx;node.scaleY=sy;
            node.opacity=s.opacity*std::clamp(SvgValue(a,"fill-opacity",1.0f),0.0f,1.0f);
            node.clipsRange.offset=static_cast<std::uint32_t>(b.clipRefs.size());
            for(const auto& [ref,evenOdd,mode]:s.clips){
                if(ref>=si||shapeNode[ref]==kMotionInvalidIndex){warn(s.line,"Empty or invalid text clip geometry; omitted.");continue;}
                MotionClipRefDef clip{};clip.sourceNodeIdx=shapeNode[ref];clip.evenOdd=evenOdd?1u:0u;clip.maskMode=mode;
                b.clipRefs.push_back(clip);++node.clipsRange.count;
            }
            textDef.ownerNodeIdx=static_cast<std::uint32_t>(b.nodes.size());
            textDef.text=b.InternString(s.text);
            textDef.fontFamily=b.InternString(family);
            shapeNode[si]=textDef.ownerNodeIdx;render.push_back(textDef.ownerNodeIdx);
            if(s.textGuideRef!=SvgTextPart::kLiteral){
                if(s.textGuideRef>=si||shapeNode[s.textGuideRef]==kMotionInvalidIndex){
                    warn(s.line,"SVG textPath has invalid path geometry; importing editable text at the original origin.");
                }else{
                    MotionTextPathDef def{};
                    def.ownerNodeIdx=textDef.ownerNodeIdx;
                    def.pathNodeIdx=shapeNode[s.textGuideRef];
                    def.pathIndex=0u;
                    def.startOffset=s.textStartOffset;
                    def.offsetIsPercent=s.textOffsetPercent?1u:0u;
                    def.side=s.textPathSide;
                    b.textPaths.push_back(def);
                }
            }
            b.nodes.push_back(node);b.texts.push_back(textDef);++res.shapes;
            continue;
        }
        std::vector<SvgContour> paths;
        const auto val=[&](const char* k,float d=0){return SvgValue(a,k,d);};
        if(s.tag=="path"){
            if(!SvgPath(SvgGet(a,"d"),paths)){warn(s.line,"Malformed path or unsupported path command; shape skipped.");++res.skipped;continue;}
            if(s.textGuide&&paths.size()>1u){
                warn(s.line,"SVG textPath uses only the first contour of a compound path.");
                paths.resize(1u);
            }
        }else{
            paths.emplace_back();auto& p=paths.back();
            if(s.tag=="rect"){
                const float x=val("x"),y=val("y"),ww=val("width"),hh=val("height");
                if(ww<=0||hh<=0)continue;
                float rx=std::clamp(val("rx",val("ry")),0.0f,ww/2),ry=std::clamp(val("ry",rx),0.0f,hh/2);
                SvgAdd(p,{x+rx,y});SvgAdd(p,{x+ww-rx,y});
                constexpr float k=.55228475f;
                if(rx>0&&ry>0)SvgCubic(p,{x+ww-rx*(1-k),y},{x+ww,y+ry*(1-k)},{x+ww,y+ry});
                SvgAdd(p,{x+ww,y+hh-ry});
                if(rx>0&&ry>0)SvgCubic(p,{x+ww,y+hh-ry*(1-k)},{x+ww-rx*(1-k),y+hh},{x+ww-rx,y+hh});
                SvgAdd(p,{x+rx,y+hh});
                if(rx>0&&ry>0)SvgCubic(p,{x+rx*(1-k),y+hh},{x,y+hh-ry*(1-k)},{x,y+hh-ry});
                SvgAdd(p,{x,y+ry});
                if(rx>0&&ry>0)SvgCubic(p,{x,y+ry*(1-k)},{x+rx*(1-k),y},{x+rx,y});
                p.closed=true;
            }else if(s.tag=="circle"||s.tag=="ellipse"){
                const float cx=val("cx"),cy=val("cy"),rx=val(s.tag=="circle"?"r":"rx"),ry=val(s.tag=="circle"?"r":"ry");
                if(rx<=0||ry<=0)continue;
                const float k=.55228475f,xx=k*rx,yy=k*ry;
                SvgAdd(p,{cx+rx,cy});
                SvgCubic(p,{cx+rx,cy+yy},{cx+xx,cy+ry},{cx,cy+ry});
                SvgCubic(p,{cx-xx,cy+ry},{cx-rx,cy+yy},{cx-rx,cy});
                SvgCubic(p,{cx-rx,cy-yy},{cx-xx,cy-ry},{cx,cy-ry});
                SvgCubic(p,{cx+xx,cy-ry},{cx+rx,cy-yy},{cx+rx,cy});p.closed=true;
            }else if(s.tag=="line"){SvgAdd(p,{val("x1"),val("y1")});SvgAdd(p,{val("x2"),val("y2")});}
            else{
                auto data=SvgGet(a,"points");SvgNumbers n{data.c_str()};float x,y;
                while(n.read(x)&&n.read(y))SvgAdd(p,{x,y});p.closed=s.tag=="polygon";
            }
        }
        float minx=1e20f,miny=1e20f,maxx=-1e20f,maxy=-1e20f;
        for(auto& p:paths){
            if(p.closed&&p.vertices.size()>2&&p.vertices.front().x==p.vertices.back().x&&p.vertices.front().y==p.vertices.back().y){
                auto& first=p.vertices.front();const auto& last=p.vertices.back();
                first.inX=last.inX;first.inY=last.inY;first.vertexFlags|=last.vertexFlags;p.vertices.pop_back();
            }
            for(const auto& v:p.vertices){minx=std::min(minx,v.x);miny=std::min(miny,v.y);maxx=std::max(maxx,v.x);maxy=std::max(maxy,v.y);}
        }
        MotionNodeDef node{};node.kind=MotionNodeKind::Shape;
        node.parentNodeIdx=s.maskParent<si?shapeNode[s.maskParent]:
            (s.groupParent<si&&shapeNode[s.groupParent]!=kMotionInvalidIndex?shapeNode[s.groupParent]:0u);
        node.blendMode=svgBlendMode(a);
        node.name=b.InternString(SvgGet(a,"id",s.tag+" "+std::to_string(res.shapes+1)));
        node.paintsRange.offset=static_cast<std::uint32_t>(b.paints.size());
        const auto addPaints=[&](const SvgAttrs& paintAttrs,float opacity,bool fillOnly){
        const auto paintVal=[&](const char* key,float fallback){return SvgValue(paintAttrs,key,fallback);};
        for(bool stroke:{false,true}){
            if(stroke&&fillOnly)continue;
            auto paint=SvgGet(paintAttrs,stroke?"stroke":"fill",stroke?"none":"black");
            if(paint=="none"||(!stroke&&s.tag=="line"))continue;
            if(paint=="currentColor")paint=SvgGet(paintAttrs,"color","black");
            MotionPaintDef p{};p.isStroke=stroke;p.enabled=1;
            p.opacity=opacity*std::clamp(paintVal(stroke?"stroke-opacity":"fill-opacity",1),0.0f,1.0f);
            p.evenOdd=SvgGet(paintAttrs,"fill-rule")=="evenodd";
            auto cap=SvgGet(paintAttrs,"stroke-linecap"),join=SvgGet(paintAttrs,"stroke-linejoin");
            p.strokeCap=cap=="round"?1:cap=="square"?2:0;
            p.strokeJoin=join=="round"?1:join=="bevel"?2:0;
            p.strokeThickness=std::max(0.0f,paintVal("stroke-width",1))*.5f*(std::hypot(t.a,t.b)+std::hypot(t.c,t.d));
            if(const auto ref=SvgLocalUrl(paint);!ref.empty()){
                const auto it=gradients.find(ref);
                if(it==gradients.end()||it->second.stops.empty()){warn(s.line,"Missing local gradient, paint skipped.");continue;}
                const auto& g=it->second;const auto& ga=g.attrs;
                const bool units=SvgGet(ga,"gradientUnits")=="userSpaceOnUse";
                const auto coord=[&](const char* key,const char* fallback,float extent,float origin){
                    auto v=SvgGet(ga,key,fallback);SvgNumbers n{v.c_str()};float result=0;if(!n.read(result))return 0.0f;
                    return *n.p=='%'?origin+extent*result/100.0f:units?result:origin+extent*result;
                };
                const float gw=units?w:maxx-minx,gh=units?h:maxy-miny,gx=units?0:minx,gy=units?0:miny;
                SvgMatrix gt;if(!SvgTransform(SvgGet(ga,"gradientTransform"),gt))warn(s.line,"Invalid gradient transform ignored.");
                SvgPoint g0,g1;
                if(g.radial){g0={coord("cx","50%",gw,gx),coord("cy","50%",gh,gy)};g1={g0.x+coord("r","50%",std::min(gw,gh),0),g0.y};}
                else {g0={coord("x1","0%",gw,gx),coord("y1","0%",gh,gy)};g1={coord("x2","100%",gw,gx),coord("y2","0%",gh,gy)};}
                g0=t.map(gt.map(g0));g1=t.map(gt.map(g1));
                p.gradX0=g0.x;p.gradY0=g0.y;p.gradX1=g1.x;p.gradY1=g1.y;
                p.style=g.radial?MotionPaintStyle::RadialGradient:MotionPaintStyle::LinearGradient;
                p.stopsRange={static_cast<std::uint32_t>(b.paintStops.size()),static_cast<std::uint32_t>(g.stops.size())};
                b.paintStops.insert(b.paintStops.end(),g.stops.begin(),g.stops.end());
            }else if(SvgColor(paint,p.solidArgb))p.style=MotionPaintStyle::Solid;
            else{warn(s.line,"Unsupported paint "+paint.substr(0,80)+"; paint skipped.");continue;}
            b.paints.push_back(p);++node.paintsRange.count;
        }
        };
        if(s.maskSource)for(const auto& layer:s.maskLayers)addPaints(layer.first,layer.second,true);
        else if(!s.clipOnly)addPaints(a,s.opacity,false);
        node.pathsRange.offset=static_cast<std::uint32_t>(b.paths.size());
        for(auto& p:paths){
            if(p.vertices.size()<((s.clipOnly&&!s.textGuide)?3u:2u))continue;
            if(b.pathVertices.size()+p.vertices.size()>2000000u){warn(s.line,"SVG path-vertex limit exceeded.");return res;}
            MotionPathDef path{};path.kind=MotionPathKind::Points;path.closed=p.closed||(s.clipOnly&&!s.textGuide);
            path.verticesRange={static_cast<std::uint32_t>(b.pathVertices.size()),static_cast<std::uint32_t>(p.vertices.size())};
            for(auto v:p.vertices){
                const auto pos=t.map({v.x,v.y}),in=t.map({v.x+v.inX,v.y+v.inY}),out=t.map({v.x+v.outX,v.y+v.outY});
                v.x=pos.x;v.y=pos.y;v.inX=in.x-pos.x;v.inY=in.y-pos.y;v.outX=out.x-pos.x;v.outY=out.y-pos.y;
                b.pathVertices.push_back(v);
            }
            b.paths.push_back(path);++node.pathsRange.count;
        }
        if((node.paintsRange.count||s.clipOnly)&&node.pathsRange.count){
            node.clipsRange.offset=static_cast<std::uint32_t>(b.clipRefs.size());
            for(const auto& [ref,evenOdd,mode]:s.clips){
                if(ref>=si||shapeNode[ref]==kMotionInvalidIndex){
                    warn(s.line,"Empty or invalid clip geometry; clipping omitted.");continue;
                }
                MotionClipRefDef clip{};clip.sourceNodeIdx=shapeNode[ref];clip.evenOdd=evenOdd?1u:0u;clip.maskMode=mode;
                b.clipRefs.push_back(clip);++node.clipsRange.count;
            }
            shapeNode[si]=static_cast<std::uint32_t>(b.nodes.size());
            if(!s.clipOnly){render.push_back(shapeNode[si]);++res.shapes;}
            b.nodes.push_back(node);
        }else if(!s.clipOnly)++res.skipped;
    }
    if(!res.shapes){warn(1,"No supported SVG shapes with paint to import.");return res;}
    MotionArtboardDef ab{};ab.name=b.InternString(artboardName);ab.width=w;ab.height=h;
    ab.nodesRange={0,static_cast<std::uint32_t>(b.nodes.size())};
    std::vector<std::vector<std::uint32_t>> children(b.nodes.size());
    for(std::uint32_t i=1;i<b.nodes.size();++i)children[b.nodes[i].parentNodeIdx].push_back(i);
    for(std::size_t i=0;i<b.nodes.size();++i){
        b.nodes[i].childrenRange={static_cast<std::uint32_t>(b.u32Indices.size()),static_cast<std::uint32_t>(children[i].size())};
        b.u32Indices.insert(b.u32Indices.end(),children[i].begin(),children[i].end());
    }
    ab.renderOrderRange={static_cast<std::uint32_t>(b.u32Indices.size()),res.shapes};
    b.u32Indices.insert(b.u32Indices.end(),render.begin(),render.end());
    b.artboards.push_back(ab);
    std::string error;res.ok=b.BuildAmobBytes(bytes,&error);
    if(!res.ok)warn(1,error);
    return res;
}
}
