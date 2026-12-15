struct SvgEditableTextRun {
    SvgAttrs attrs;
    std::string text;
    int line=0;
    float opacity=1.0f;
    float x=0.0f,y=0.0f;
    std::string nodeName;
};

bool SvgTextStyleProperty(std::string_view key){
    for(std::string_view property:{"fill","fill-opacity","stroke","color","visibility","font-family","font-size",
        "font-weight","font-style","text-anchor","xml:space","white-space","letter-spacing","word-spacing",
        "dominant-baseline","alignment-baseline","baseline-shift","text-decoration","writing-mode"})
        if(key==property)return true;
    return false;
}

// AMOB stores an editable UTF-8 run on one node. SVG chunks whose horizontal
// origin is known without shaping can become separate nodes. Do not guess the
// advance of an earlier shaped run to place a relative or inline style change.
template<class Warn>
std::vector<SvgEditableTextRun> SvgEditableTextRuns(std::size_t rootIndex,const std::vector<SvgElement>& elements,
    const SvgAttrs& rootAttrs,SvgAttrs inherited,float parentOpacity,const std::vector<SvgCssRule>& rules,
    aero::FontAtlas* fonts,const Warn& warn){
    std::vector<SvgEditableTextRun> runs;
    const auto& root=elements[rootIndex];
    for(const auto& entry:rootAttrs)
        if(SvgTextStyleProperty(entry.first)&&!inherited.count(entry.first)&&entry.second!="inherit")
            inherited.emplace(entry);
    auto styleOf=[](const SvgAttrs& all){
        SvgAttrs selected;
        for(const auto& entry:all)if(SvgTextStyleProperty(entry.first))selected.emplace(entry);
        return selected;
    };
    float cursorX=0.0f,cursorY=0.0f,relativeX=0.0f;
    bool omittedAdvance=false;
    bool xKnown=true;
    bool explicitPosition=false;
    bool pendingSpace=false;
    bool anyText=false;
    bool reportInlineStyle=false,reportPosition=false;
    std::size_t bytes=0;
    bool tooLarge=false;

    const auto readPosition=[&](const SvgAttrs& attrs,const char* key,int line,float& value){
        const auto raw=SvgTrim(SvgGet(attrs,key));
        if(raw.empty())return false;
        SvgNumbers numbers{raw.c_str()};
        if(!numbers.read(value)){
            warn(line,std::string("Unsupported SVG text ")+key+" coordinate; ignored.");
            return false;
        }
        if(*numbers.p&&std::string_view(numbers.p)!="px"){
            warn(line,std::string("Only one unitless or px value is supported for SVG text ")+key+"; ignored.");
            return false;
        }
        return true;
    };
    const auto visit=[&](std::size_t index,SvgAttrs style,float opacity,std::string name,auto& self)->void{
        const auto& element=elements[index];
        const auto own=index==rootIndex?rootAttrs:SvgCascade(element,rules,warn);
        if(SvgGet(own,"display")=="none")return;
        if(index!=rootIndex){
            for(const auto& kv:own){
                if(SvgTextStyleProperty(kv.first)&&kv.second!="inherit")style[kv.first]=kv.second;
            }
            opacity*=std::clamp(SvgValue(own,"opacity",1.0f),0.0f,1.0f);
            const auto label=SvgGet(own,"id");
            if(!label.empty())name=label;
            for(const char* key:{"transform","clip-path","mask","filter","rotate","textLength","lengthAdjust"}){
                const auto value=SvgGet(own,key);
                if(!value.empty()&&value!="none")
                    warn(element.line,std::string("Unsupported element-level SVG span ")+key+"; ignored.");
            }
        }
        float value=0;
        if(readPosition(own,"x",element.line,value)){cursorX=value;relativeX=0.0f;omittedAdvance=false;xKnown=true;explicitPosition=true;}
        if(readPosition(own,"y",element.line,value)){cursorY=value;explicitPosition=true;}
        if(readPosition(own,"dx",element.line,value)&&value!=0.0f){if(xKnown)cursorX+=value;else relativeX+=value;explicitPosition=true;}
        if(readPosition(own,"dy",element.line,value)&&value!=0.0f){cursorY+=value;explicitPosition=true;}
        const auto visibility=SvgGet(style,"visibility");
        const bool hidden=visibility=="hidden"||visibility=="collapse";
        const auto preserve=SvgGet(style,"xml:space")=="preserve"||SvgGet(style,"white-space")=="pre";
        for(const auto& part:element.textParts){
            if(tooLarge)return;
            if(part.child!=SvgTextPart::kLiteral){
                const auto& child=elements[part.child];
                if(child.foreign||child.tag!="tspan"){
                    if(child.tag!="title"&&child.tag!="desc")
                        warn(child.line,"Unsupported SVG textPath or non-tspan layout; child skipped.");
                    continue;
                }
                self(part.child,style,opacity,name,self);
                continue;
            }
            std::string content;
            if(preserve){
                if(pendingSpace&&!part.text.empty())content+=' ';
                pendingSpace=false;
                content+=part.text;
            }else{
                for(const unsigned char ch:part.text){
                    if(ch==' '||ch=='\r'||ch=='\n'||ch=='\t'){
                        pendingSpace=anyText||!content.empty();
                        continue;
                    }
                    if(pendingSpace)content+=' ';
                    content+=static_cast<char>(ch);pendingSpace=false;
                }
            }
            if(content.empty())continue;
            anyText=true;
            if(hidden){
                if(!reportPosition)warn(element.line,"Hidden SVG text span advances are not measured when placing subsequent inline text.");
                reportPosition=true;
                xKnown=false;omittedAdvance=true;
                continue;
            }
            bytes+=content.size();
            if(bytes>65536u||runs.size()>=512u){tooLarge=true;break;}
            const bool styleChanged=!runs.empty()&&
                (styleOf(runs.back().attrs)!=styleOf(style)||runs.back().opacity!=opacity);
            if(!xKnown&&!omittedAdvance&&fonts&&!runs.empty()&&(explicitPosition||styleChanged)){
                const auto& prev=runs.back();
                const auto prevAnchor=SvgGet(prev.attrs,"text-anchor","start");
                if(prevAnchor=="start"&&SvgGet(style,"text-anchor","start")=="start"&&
                    prev.text.find_first_of("\r\n")==std::string::npos){
                    auto family=SvgTrim(SvgGet(prev.attrs,"font-family"));
                    if(const auto comma=family.find(',');comma!=std::string::npos)family=SvgTrim(family.substr(0,comma));
                    if(family.size()>=2&&(family.front()=='\''||family.front()=='"')&&family.back()==family.front())
                        family=family.substr(1,family.size()-2u);
                    const auto sizeText=SvgTrim(SvgGet(prev.attrs,"font-size"));
                    SvgNumbers sizeNum{sizeText.c_str()};float size=0.0f;
                    if(!sizeNum.read(size)||(*sizeNum.p&&std::string_view(sizeNum.p)!="px"))size=16.0f;
                    const auto weightText=SvgGet(prev.attrs,"font-weight","normal");
                    SvgNumbers weightNum{weightText.c_str()};float weight=400.0f;
                    if(weightText=="bold")weight=700.0f;
                    else if(!weightNum.read(weight)||*weightNum.p||weight<1||weight>1000)weight=400.0f;
                    const auto slant=SvgGet(prev.attrs,"font-style");
                    if(size>=0.1f&&size<=4096.0f){
                        const auto layout=fonts->MeasureLayout(prev.text,family,size,1000000.0f,
                            aero::TextWrapping::NoWrap,0.0f,static_cast<int>(weight),slant=="italic"||slant=="oblique");
                        if(std::isfinite(layout.totalWidth)&&layout.totalWidth>=0.0f){
                            cursorX=prev.x+layout.totalWidth+relativeX;
                            xKnown=std::isfinite(cursorX);
                            relativeX=0.0f;
                        }
                    }
                }
            }
            bool admitted=false;
            if(runs.empty()||explicitPosition||styleChanged){
                if(xKnown){
                    auto effective=style;
                    if(index==rootIndex)for(const char* key:{"rotate","textLength","lengthAdjust"})
                        if(own.count(key))effective[key]=own.at(key);
                    runs.push_back({std::move(effective),std::move(content),element.line,opacity,cursorX,cursorY,name});
                    admitted=true;
                }else if(explicitPosition&&!reportPosition){
                    warn(element.line,"SVG inline span needs a shaped horizontal advance; relative placement ignored unless x is specified.");
                    reportPosition=true;
                }
            }
            if(!admitted&&!runs.empty()){
                if(!reportInlineStyle&&(styleOf(runs.back().attrs)!=styleOf(style)||runs.back().opacity!=opacity)){
                    warn(element.line,"Unpositioned mixed-style SVG text cannot split into independently editable spans; text retained in the preceding span style.");
                    reportInlineStyle=true;
                }
                runs.back().text+=content;
            }
            explicitPosition=false;
            relativeX=0.0f;
            xKnown=false;
        }
    };
    const auto name=SvgGet(rootAttrs,"id","Text");
    visit(rootIndex,std::move(inherited),parentOpacity,name,visit);
    if(tooLarge){warn(root.line,"SVG text exceeds 64 KiB or 512 positioned spans; element skipped.");return {};}
    std::unordered_map<std::string,unsigned> names;
    for(auto& run:runs){
        const auto n=++names[run.nodeName];
        if(n>1u)run.nodeName+=" "+std::to_string(n);
    }
    return runs;
}
