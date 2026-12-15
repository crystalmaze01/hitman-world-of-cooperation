#pragma once
#include <algorithm>

namespace coop::hub {
// Coordinates are in the same display units as the active viewport.
// The title and footer stay fixed. Only the content between them scrolls.
enum class Panel { Join, Waiting, Session, Section };
struct PanelLayout {
    float scale,width,height,padding,heading,footer,gap,body;
    bool valid() const { return body>0; }
    float BackWidth(bool links) const { return links ? (width-2*gap)*.50f : width; }
    float LinkWidth() const { return (width-2*gap)*.25f; }
};
inline PanelLayout Layout(float w,float h,float preference,Panel panel,bool extra=false) {
    if (!(w>=320 && h>=220)) return {};
    const bool section=panel==Panel::Section;
    const float relative=std::min(w/1920.f,h/1080.f);
    const float fit=std::min(w/(section?1136.f:940.f),h/750.f);
    const float scale=std::clamp(std::min(fit,std::clamp(relative,.82f,1.7f)*
        std::clamp(preference,.8f,1.6f)),.55f,2.f);
    const float width=std::min(w*.93f,scale*(section?1100.f:panel==Panel::Session?936.f:832.f));
    const float requested=section ? 760.f : panel==Panel::Session ? 634.f :
        panel==Panel::Waiting ? (extra?566.f:405.f) : 382.f;
    const float height=std::min(h*.89f,scale*requested);
    const float padding=22.f*scale,heading=104.f*scale,footer=66.f*scale,gap=2.f*scale;
    return {scale,width,height,padding,heading,footer,gap,height-heading-footer-gap};
}
}
