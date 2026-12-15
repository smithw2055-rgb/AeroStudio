std::vector<MotionAuthoringController::HostBindingView> MotionAuthoringController::GetHostBindings() const {
    using namespace aero::motion;
    std::vector<HostBindingView> out;
    if (!loaded_ || IsAnim2d() || !EnsureCachedDocView()) return out;
    const auto& doc = cachedDocOwner_.View();
    const auto model = FindMotionHostProfile(doc);
    const auto machine = ActiveStateMachineIndex();
    if (model == kMotionInvalidIndex || machine >= doc.stateMachines.size()) return out;
    for (const auto& row : doc.bindings) {
        if (row.viewModelIdx != model || row.targetDomain != kMotionHostStateMachineDomain ||
            row.targetNodeOrSmIdx != machine || row.flags != 0u) continue;
        const auto* field = ResolveMotionHostField(doc, row);
        const auto* input = ResolveMotionHostInput(doc, machine, row.targetPropOrInput);
        if (!field || !input || field->fieldKind != MotionHostFieldKind(input->kind)) continue;
        const auto name = doc.ResolveString(field->name);
        if (!IsMotionHostAlias(name)) continue;
        out.push_back({std::string(name), std::string(doc.ResolveString(input->name)),
                       row.targetPropOrInput, static_cast<std::uint8_t>(input->kind)});
    }
    return out;
}

bool MotionAuthoringController::SetHostBinding(std::string_view name, std::uint32_t inputIndex) {
    using namespace aero::motion;
    if (!loaded_ || !session_ || IsAnim2d() || liveDragActive_ || !IsMotionHostAlias(name) ||
        inputIndex > 65535u || !EnsureCachedDocView()) return false;
    const auto& doc = cachedDocOwner_.View();
    const auto machine = ActiveStateMachineIndex();
    const auto* input = ResolveMotionHostInput(doc, machine, inputIndex);
    if (!input) return false;
    const auto kind = MotionHostFieldKind(input->kind);
    if (kind == 255u || doc.FindSmInputIndexByHash(machine, HashMotionName64(name)) >= 0) return false;

    MotionDocumentBuilder builder;
    CloneMotionViewToBuilder(doc, builder);
    auto model = FindMotionHostProfile(doc);
    if (model == kMotionInvalidIndex) {
        // Do not modify an ambiguous or externally authored profile.
        for (const auto& vm : doc.viewModels)
            if (doc.ResolveString(vm.name) == kMotionHostProfileName) return false;
        model = static_cast<std::uint32_t>(builder.viewModels.size());
        builder.viewModels.push_back({builder.InternString(kMotionHostProfileName),
                                      {static_cast<std::uint32_t>(builder.vmFields.size()), 0u}});
    }

    auto& range = builder.viewModels[model].fieldsRange;
    if (range.offset > doc.vmFields.size() || range.count > doc.vmFields.size() - range.offset) return false;
    std::uint32_t field = kMotionInvalidIndex;
    std::uint32_t vacant = kMotionInvalidIndex;
    for (std::uint32_t i = 0; i < range.count; ++i) {
        if (doc.ResolveString(doc.vmFields[range.offset + i].name) == name) {
            if (field != kMotionInvalidIndex) return false;
            field = i;
        }
        if (vacant == kMotionInvalidIndex && std::none_of(builder.bindings.begin(), builder.bindings.end(),
            [=](const auto& row) { return row.viewModelIdx == model && row.fieldIdx == i; })) vacant = i;
    }
    if (field == kMotionInvalidIndex) {
        field = vacant;
        MotionViewModelFieldDef def{};
        def.name = builder.InternString(name);
        def.fieldKind = kind;
        if (field != kMotionInvalidIndex) {
            builder.vmFields[range.offset + field] = def;
        } else {
            const auto pos = range.offset + range.count;
            for (std::uint32_t i = 0; i < builder.viewModels.size(); ++i) {
                if (i == model) continue;
                auto& other = builder.viewModels[i].fieldsRange;
                if (other.count == 0u) continue;
                if (other.offset >= pos) {
                    ++other.offset;
                } else if (other.count > pos - other.offset) {
                    return false; // Overlapping ranges cannot be safely extended.
                }
            }
            builder.vmFields.insert(builder.vmFields.begin() + pos, def);
            field = range.count++;
        }
    }
    auto& def = builder.vmFields[range.offset + field];
    if (def.fieldKind != kind) {
        const bool usedElsewhere = std::any_of(builder.bindings.begin(), builder.bindings.end(), [=](const auto& row) {
            return row.viewModelIdx == model && row.fieldIdx == field &&
                (row.targetNodeOrSmIdx != machine || row.targetDomain != kMotionHostStateMachineDomain || row.flags != 0u);
        });
        if (usedElsewhere) return false;
        def.fieldKind = kind;
        def.defaultFloat = 0.0f;
        def.defaultU32 = 0u;
    }
    builder.bindings.erase(std::remove_if(builder.bindings.begin(), builder.bindings.end(), [=](const auto& row) {
        return row.viewModelIdx == model && row.fieldIdx == field && row.targetNodeOrSmIdx == machine &&
            row.targetDomain == kMotionHostStateMachineDomain && row.flags == 0u;
    }), builder.bindings.end());
    builder.bindings.push_back({model, field, machine, static_cast<std::uint16_t>(inputIndex),
                                kMotionHostStateMachineDomain, 0u});
    return CommitShapeListenerEdit(builder, "Set Motion Host Binding " + std::string(name));
}

bool MotionAuthoringController::RemoveHostBinding(std::string_view name) {
    using namespace aero::motion;
    if (!loaded_ || !session_ || IsAnim2d() || liveDragActive_ || !IsMotionHostAlias(name) ||
        !EnsureCachedDocView()) return false;
    const auto& doc = cachedDocOwner_.View();
    const auto machine = ActiveStateMachineIndex();
    const auto model = FindMotionHostProfile(doc);
    if (model == kMotionInvalidIndex || machine >= doc.stateMachines.size()) return false;
    MotionDocumentBuilder builder;
    CloneMotionViewToBuilder(doc, builder);
    const auto count = builder.bindings.size();
    builder.bindings.erase(std::remove_if(builder.bindings.begin(), builder.bindings.end(), [&](const auto& row) {
        if (row.viewModelIdx != model || row.targetDomain != kMotionHostStateMachineDomain ||
            row.targetNodeOrSmIdx != machine || row.flags != 0u) return false;
        const auto* field = ResolveMotionHostField(doc, row);
        return field && doc.ResolveString(field->name) == name;
    }), builder.bindings.end());
    if (count == builder.bindings.size()) return false;
    return CommitShapeListenerEdit(builder, "Remove Motion Host Binding " + std::string(name));
}
