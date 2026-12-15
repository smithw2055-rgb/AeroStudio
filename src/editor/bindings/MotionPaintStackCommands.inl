    // Design-only vector paint stack. Values travel as text so invalid numeric
    // input never silently mutates an existing paint.
    auto motionPaintFloat=[](std::string_view input,float& value) {
        const std::string text(input);
        char* end=nullptr;
        value=std::strtof(text.c_str(),&end);
        if (end==text.c_str()) return false;
        while (*end && std::isspace(static_cast<unsigned char>(*end))) ++end;
        return !*end && std::isfinite(value);
    };
    auto motionPaintColor=[](std::string_view text,std::uint32_t& argb) {
        while (!text.empty()&&std::isspace(static_cast<unsigned char>(text.front()))) text.remove_prefix(1);
        while (!text.empty()&&std::isspace(static_cast<unsigned char>(text.back()))) text.remove_suffix(1);
        if (!text.empty()&&text.front()=='#') text.remove_prefix(1);
        if (text.size()!=6u&&text.size()!=8u) return false;
        std::uint32_t value=0u;
        for (char ch:text) {
            unsigned digit=0u;
            if (ch>='0'&&ch<='9') digit=static_cast<unsigned>(ch-'0');
            else if (ch>='a'&&ch<='f') digit=static_cast<unsigned>(ch-'a')+10u;
            else if (ch>='A'&&ch<='F') digit=static_cast<unsigned>(ch-'A')+10u;
            else return false;
            value=(value<<4u)|digit;
        }
        argb=text.size()==6u?value|0xff000000u:value;
        return true;
    };
    auto motionPaintAllowed=[this](std::uint32_t node) {
        if (motionInteractivePreview_ || motionStageMode_!=MotionStageMode::Design ||
            !motionEditor_.IsLoaded() || motionEditor_.IsAnim2d() || IsMotionNodeLocked(node)) return false;
        const auto nodes=motionEditor_.GetNodes();
        return node<nodes.size() && nodes[node].kind==static_cast<std::uint8_t>(aero::motion::MotionNodeKind::Shape);
    };
    auto showMotionPaint=[this,motionPaintAllowed](std::uint32_t node,std::int64_t index,bool selectDefault) {
        if (!motionPaintAllowed(node)) return false;
        const auto stack=motionEditor_.GetMotionVectorPaints(node);
        if (selectDefault && index<0 && !stack.empty()) index=0;
        if (index>=static_cast<std::int64_t>(stack.size())) index=static_cast<std::int64_t>(stack.size())-1;
        MotionAuthoringController::MotionVectorPaintInfo paint;
        paint.style=1u;
        paint.x1=64.0f;
        if (index>=0) paint=stack[static_cast<std::size_t>(index)];
        const auto hex=[](std::uint32_t value) {
            std::string out="#00000000";
            constexpr char digits[]="0123456789ABCDEF";
            for (std::size_t i=8u;i>0u;--i) { out[i]=digits[value&15u]; value>>=4u; }
            return out;
        };
        std::string stops;
        for (const auto& stop:paint.stops) {
            if (!stops.empty()) stops+=';';
            stops+=std::to_string(stop.first)+":"+hex(stop.second);
        }
        if (stops.empty()) stops="0:#FFFFFFFF;1:#FF000000";
        const std::string coords=std::to_string(paint.x0)+","+std::to_string(paint.y0)+","+
            std::to_string(paint.x1)+","+std::to_string(paint.y1);
        const auto root=appHost_.RootScriptObject();
        if (!root.valid()) return false;
        const auto integer=[](std::int64_t v){return aero::UnifiedValue{v};};
        const auto str=[](std::string_view v){return aero::UnifiedValue{aero::StringValue{v}};};
        return appHost_.InvokeScriptMethod(root,"HostEditMotionPaintStack",
            {integer(node),integer(index),integer(static_cast<std::int64_t>(stack.size())),integer(paint.style),
             aero::UnifiedValue{paint.stroke},aero::UnifiedValue{paint.enabled},
             str(hex(paint.argb)),str(std::to_string(paint.opacity)),str(std::to_string(paint.width)),str(coords),str(stops)});
    };
    reg("motion_paint_stack_open",[this,showMotionPaint](const EditorCommandPayload& p) {
        const auto node=static_cast<std::uint32_t>(p.GetExtraInt("nodeIndex",motionEditor_.SelectedNodeIndex()));
        return showMotionPaint(node,p.GetExtraInt("paintIndex",-1),p.extras.count("paintIndex")==0u);
    });
    reg("motion_paint_stack_apply",[this,motionPaintAllowed,motionPaintFloat,motionPaintColor,showMotionPaint](const EditorCommandPayload& p) {
        const auto node=static_cast<std::uint32_t>(p.GetExtraInt("nodeIndex",motionEditor_.SelectedNodeIndex()));
        if (!motionPaintAllowed(node)) return false;
        const auto fail=[&]() {
            if (const auto root=appHost_.RootScriptObject();root.valid())
                (void)appHost_.InvokeScriptMethod(root,"HostMotionPaintStackError",{aero::UnifiedValue{
                    aero::StringValue{std::string_view{"Check the color, opacity, width, gradient endpoints and stops."}}}});
            return false;
        };
        MotionAuthoringController::MotionVectorPaintInfo paint;
        const auto index=p.GetExtraInt("paintIndex",-1);
        if (index<-1||index>0x7fffffff) return fail();
        paint.index=static_cast<std::uint32_t>(index);
        const auto style=p.GetExtraInt("style",1);
        if (style<1||style>3) return fail();
        paint.style=static_cast<std::uint8_t>(style);
        paint.enabled=p.GetExtraBool("enabled",true);
        paint.stroke=p.GetExtraBool("stroke",false);
        if (!motionPaintColor(p.GetExtraString("argb","#FFFFFFFF"),paint.argb) ||
            !motionPaintFloat(p.GetExtraString("opacity","1"),paint.opacity) ||
            !motionPaintFloat(p.GetExtraString("width","1"),paint.width)) return fail();
        if (paint.style!=1u) {
            const auto coords=p.GetExtraString("coords","0,0,64,0");
            float* fields[]={&paint.x0,&paint.y0,&paint.x1,&paint.y1};
            std::size_t from=0u;
            for (std::size_t i=0;i<4u;++i) {
                const auto sep=coords.find(',',from);
                if ((i<3u)==(sep==std::string::npos) ||
                    !motionPaintFloat(std::string_view(coords).substr(from,sep==std::string::npos?sep:sep-from),*fields[i])) return fail();
                if (sep!=std::string::npos) from=sep+1u;
            }
            const auto value=p.GetExtraString("stops","");
            for (std::size_t begin=0;begin<value.size();) {
                const auto end=value.find(';',begin);
                const auto pair=std::string_view(value).substr(begin,end==std::string::npos?end:end-begin);
                const auto colon=pair.find(':');
                float position=0.0f;
                std::uint32_t argb=0u;
                if (colon==std::string_view::npos||!motionPaintFloat(pair.substr(0,colon),position)||
                    !motionPaintColor(pair.substr(colon+1),argb)||paint.stops.size()>=64u) return fail();
                paint.stops.emplace_back(position,argb);
                if (end==std::string::npos) break;
                begin=end+1u;
            }
        }
        if (!motionEditor_.UpsertMotionVectorPaint(node,paint)) return fail();
        SyncMotionNodeInspectorToUi();
        (void)RenderMotionViewportAndPublishTexture();
        if (p.GetExtraBool("refreshPaintUi",false)) {
            const auto saved=motionEditor_.GetMotionVectorPaints(node);
            (void)showMotionPaint(node,index<0?static_cast<std::int64_t>(saved.size())-1:index,false);
        }
        return true;
    });
    reg("motion_paint_stack_move",[this,motionPaintAllowed,showMotionPaint](const EditorCommandPayload& p) {
        const auto node=static_cast<std::uint32_t>(p.GetExtraInt("nodeIndex",motionEditor_.SelectedNodeIndex()));
        const auto index=p.GetExtraInt("paintIndex",-1);
        const auto direction=static_cast<int>(p.GetExtraInt("direction",0));
        if (!motionPaintAllowed(node)||index<0||!motionEditor_.MoveMotionVectorPaint(node,static_cast<std::uint32_t>(index),direction))
            return false;
        SyncMotionNodeInspectorToUi();
        (void)RenderMotionViewportAndPublishTexture();
        if (p.GetExtraBool("refreshPaintUi",false)) (void)showMotionPaint(node,index+direction,false);
        return true;
    });
    reg("motion_paint_stack_remove",[this,motionPaintAllowed,showMotionPaint](const EditorCommandPayload& p) {
        const auto node=static_cast<std::uint32_t>(p.GetExtraInt("nodeIndex",motionEditor_.SelectedNodeIndex()));
        const auto index=p.GetExtraInt("paintIndex",-1);
        if (!motionPaintAllowed(node)||index<0||!motionEditor_.RemoveMotionVectorPaint(node,static_cast<std::uint32_t>(index)))
            return false;
        SyncMotionNodeInspectorToUi();
        (void)RenderMotionViewportAndPublishTexture();
        if (p.GetExtraBool("refreshPaintUi",false)) (void)showMotionPaint(node,index,false);
        return true;
    });
