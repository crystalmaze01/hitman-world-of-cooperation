#pragma once
// Read the controller's actual key/value pairs. Do not copy dynamic objects
// or retain the game-owned strings after the hook returns.
struct PageActionView {
    const ZDynamicObject* object=nullptr;
    using Fields=TArray<SDynamicObjectKeyValuePair>;
    PageActionView Single() const {
        if (!object) return {};
        const auto* list=object->As<TArray<ZDynamicObject>>();
        if (!list) return *this;
        if (list->size()!=1) return {};
        return {&(*list)[0]};
    }
    bool Present() const { return object!=nullptr; }
    size_t Count() const {
        const auto* fields=object?object->As<Fields>():nullptr;
        return fields?fields->size():0;
    }
    PageActionView Field(std::string_view key) const {
        const auto* fields=object?object->As<Fields>():nullptr;
        if (!fields || fields->size()>12) return {};
        PageActionView found;
        for (const auto& member:*fields) {
            if (!member.sKey.c_str() || member.sKey.ToStringView()!=key) continue;
            if (found.object) return {};
            found.object=&member.value;
        }
        return found;
    }
    std::string_view Text() const {
        const auto* value=object?object->As<ZString>():nullptr;
        return value && value->c_str()?value->ToStringView():std::string_view{};
    }
};
