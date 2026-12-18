struct SvgTextPart {
    static constexpr std::size_t kLiteral=static_cast<std::size_t>(-1);
    std::string text;
    std::size_t child=kLiteral;
};

struct SvgElement {
    std::string tag, content;
    SvgAttrs attrs;
    int line=0;
    bool foreign=false;
    std::vector<std::size_t> children;
    std::vector<SvgTextPart> textParts;
};

struct SvgCssDecl { std::string key, value; bool important=false; };
struct SvgCssRule {
    std::string tag,id;
    std::vector<std::string> classes;
    std::vector<SvgCssDecl> declarations;
    unsigned specificity=0;
};

bool SvgIsShape(std::string_view tag){
    return tag=="path"||tag=="rect"||tag=="circle"||tag=="ellipse"||tag=="line"||tag=="polyline"||tag=="polygon";
}

bool SvgCssProperty(std::string_view key){
    for(std::string_view s:{"color","fill","fill-opacity","fill-rule","stroke","stroke-opacity","stroke-width",
        "stroke-linecap","stroke-linejoin","stroke-dasharray","stroke-dashoffset","stroke-miterlimit","opacity",
        "font-family","font-size","font-weight","font-style","text-anchor","letter-spacing","word-spacing",
        "dominant-baseline","alignment-baseline","baseline-shift","text-decoration","writing-mode","white-space",
        "display","visibility","clip-path","clip-rule","mask","mask-type","mix-blend-mode","filter","vector-effect","stop-color","stop-opacity"})
        if(s==key)return true;
    return false;
}

template<class Warn>
std::vector<SvgCssDecl> SvgCssDeclarations(const std::string& text,int line,const Warn& warn){
    std::vector<SvgCssDecl> out;
    std::size_t start=0;
    while(start<text.size()){
        const auto end=text.find(';',start);
        const auto decl=SvgTrim(text.substr(start,end==std::string::npos?end:end-start));
        const auto colon=decl.find(':');
        if(colon!=std::string::npos){
            auto key=SvgTrim(decl.substr(0,colon)), value=SvgTrim(decl.substr(colon+1));
            const auto bang=value.rfind('!');
            const bool important=bang!=std::string::npos&&SvgTrim(value.substr(bang+1))=="important";
            if(important)value=SvgTrim(value.substr(0,bang));
            if(SvgCssProperty(key)){
                if(!value.empty())out.push_back({std::move(key),std::move(value),important});
            }else warn(line,"Unsupported CSS property '"+key.substr(0,60)+"'.");
        }else if(!decl.empty())warn(line,"Malformed CSS declaration ignored.");
        if(end==std::string::npos)break;
        start=end+1;
    }
    return out;
}

bool SvgCssParseSelector(std::string_view s,SvgCssRule& out){
    auto ident=[&](std::size_t& i){
        const auto first=i;
        while(i<s.size()){
            const unsigned char c=s[i];
            if(!std::isalnum(c)&&c!='_'&&c!='-')break;
            ++i;
        }
        return std::string(s.substr(first,i-first));
    };
    std::size_t i=0;
    if(!s.empty()&&s.front()=='*')++i;
    else if(!s.empty()&&s.front()!='#'&&s.front()!='.'){
        out.tag=ident(i);
        if(out.tag.empty())return false;
    }
    while(i<s.size()){
        const char prefix=s[i++];
        auto val=ident(i);
        if(val.empty())return false;
        if(prefix=='.')out.classes.push_back(std::move(val));
        else if(prefix=='#'&&out.id.empty())out.id=std::move(val);
        else return false;
    }
    out.specificity=(out.id.empty()?0u:65536u)+static_cast<unsigned>(out.classes.size())*256u+(out.tag.empty()?0u:1u);
    return !s.empty();
}

bool SvgCssMatches(const SvgCssRule& rule,const SvgElement& e){
    if(!rule.tag.empty()&&rule.tag!=e.tag)return false;
    if(!rule.id.empty()&&SvgGet(e.attrs,"id")!=rule.id)return false;
    if(rule.classes.empty())return true;
    const auto names=SvgGet(e.attrs,"class");
    for(const auto& want:rule.classes){
        bool found=false;
        for(std::size_t i=0;i<names.size();){
            const auto first=names.find_first_not_of(" \t\r\n\f",i);
            if(first==std::string::npos)break;
            const auto last=names.find_first_of(" \t\r\n\f",first);
            if(names.compare(first,last==std::string::npos?last:last-first,want)==0){found=true;break;}
            if(last==std::string::npos)break;
            i=last+1;
        }
        if(!found)return false;
    }
    return true;
}

template<class Warn>
void SvgCssParse(std::string css,int line,std::vector<SvgCssRule>& rules,const Warn& warn){
    // Replace comments once, in a forward pass.
    std::string clean;
    for(std::size_t i=0;i<css.size();){
        const auto first=css.find("/*",i);
        if(first==std::string::npos){clean.append(css,i,std::string::npos);break;}
        clean.append(css,i,first-i);
        const auto last=css.find("*/",first+2);
        if(last==std::string::npos){warn(line,"Unclosed CSS comment ignored.");break;}
        clean+=' '; i=last+2;
    }
    for(std::size_t i=0;i<clean.size();){
        const auto open=clean.find('{',i);
        const auto semi=clean.find(';',i);
        auto header=SvgTrim(clean.substr(i,std::min(open,semi)-i));
        if(header.empty()){if(open==std::string::npos)break;i=open+1;continue;}
        if(semi<open){
            warn(line,"Unsupported CSS at-rule or statement ignored.");
            i=semi+1;continue;
        }
        if(open==std::string::npos)break;
        std::size_t close=open+1;
        unsigned depth=1;
        for(;close<clean.size();++close){
            if(clean[close]=='{')++depth;
            else if(clean[close]=='}'&&--depth==0)break;
        }
        if(depth){warn(line,"Unclosed CSS rule ignored.");return;}
        i=close+1;
        if(header.front()=='@'){warn(line,"Unsupported CSS at-rule ignored.");continue;}
        const auto decl=SvgCssDeclarations(clean.substr(open+1,close-open-1),line,warn);
        for(std::size_t start=0;start<header.size();){
            if(rules.size()==512){warn(line,"CSS rule limit reached; remaining rules ignored.");return;}
            const auto end=header.find(',',start);
            const auto sel=SvgTrim(header.substr(start,end==std::string::npos?end:end-start));
            SvgCssRule rule;
            if(sel.size()<=128&&SvgCssParseSelector(sel,rule)){
                rule.declarations=decl;
                rules.push_back(std::move(rule));
            }else warn(line,"Unsupported CSS selector '"+sel.substr(0,80)+"'.");
            if(end==std::string::npos)break;
            start=end+1;
        }
    }
}

template<class Warn>
SvgAttrs SvgCascade(const SvgElement& e,const std::vector<SvgCssRule>& rules,const Warn& warn){
    auto own=e.attrs;
    std::unordered_map<std::string,unsigned> precedence;
    const auto apply=[&](const SvgCssDecl& d,unsigned specificity){
        const unsigned rank=specificity+(d.important?0x80000000u:0);
        if(rank>=precedence[d.key]){
            own[d.key]=d.value;
            precedence[d.key]=rank;
        }
    };
    for(const auto& rule:rules){
        if(!SvgCssMatches(rule,e))continue;
        for(const auto& d:rule.declarations)apply(d,rule.specificity+1u);
    }
    if(const auto style=e.attrs.find("style");style!=e.attrs.end())
        for(const auto& d:SvgCssDeclarations(style->second,e.line,warn))apply(d,0x40000000u);
    return own;
}

SvgMatrix SvgViewBox(const SvgAttrs& own,float& w,float& h){
    auto box=SvgGet(own,"viewBox"); SvgNumbers n{box.c_str()};
    float x=0,y=0,bw=0,bh=0;
    if(!n.read(x)||!n.read(y)||!n.read(bw)||!n.read(bh)||bw<=0||bh<=0)return {};
    if(w<=0||SvgGet(own,"width").find('%')!=std::string::npos)w=bw;
    if(h<=0||SvgGet(own,"height").find('%')!=std::string::npos)h=bh;
    float sx=w/bw,sy=h/bh;
    const auto p=SvgGet(own,"preserveAspectRatio","xMidYMid meet");
    if(p=="none")return {sx,0,0,sy,-x*sx,-y*sy};
    sx=sy=p.find("slice")!=std::string::npos?std::max(sx,sy):std::min(sx,sy);
    const float ax=p.find("xMin")!=std::string::npos?0:p.find("xMax")!=std::string::npos?1:.5f;
    const float ay=p.find("YMin")!=std::string::npos?0:p.find("YMax")!=std::string::npos?1:.5f;
    return {sx,0,0,sy,ax*(w-bw*sx)-x*sx,ay*(h-bh*sy)-y*sy};
}

std::string SvgLocalUrl(std::string value){
    value=SvgTrim(std::move(value));
    if(value.size()<7||value.compare(0,4,"url(")!=0||value.back()!=')')return {};
    value=SvgTrim(value.substr(4,value.size()-5));
    if(value.size()>=2&&(value.front()=='\''||value.front()=='"')&&value.back()==value.front())
        value=value.substr(1,value.size()-2);
    if(value.size()<2||value.front()!='#')return {};
    return value.substr(1);
}
