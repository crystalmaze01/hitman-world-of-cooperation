// Feed literal menu callbacks through the production parser and mailbox.
// Each line starts with the expected destination followed by JSON. A modal
// must stay inert until the game expands an individual button callback.
#include "coop/NativeHub.h"
#include <iostream>
#include <vector>
#include <any>
#include <utility>

// Use the exact native adapter against typed stand-ins in addition to the
// serialized callbacks from the installed page fixtures.
namespace {
struct ZString {
    std::string s;
    const char* c_str() const {return s.c_str();}
    std::string_view ToStringView() const {return s;}
};
template<class T> using TArray=std::vector<T>;
struct ZDynamicObject {
    std::any data;
    template<class T> const T* As() const { return std::any_cast<T>(&data); }
};
struct SDynamicObjectKeyValuePair {ZString sKey;ZDynamicObject value;};
#include "../plugin/Src/PageActionView.h"

bool Typed(const std::string& id,coop::hub::Surface page,coop::hub::Action expected) {
    using namespace coop::hub;
    using Fields=TArray<SDynamicObjectKeyValuePair>;
    const ZDynamicObject config{Fields{{{"view"},{ZString{"menu3.modal.ModalDialogGeneric"}}},{{"id"},{ZString{id}}}}};
    const ZDynamicObject modal{Fields{{{"config"},config}}};
    const ZDynamicObject action{Fields{{{"show-modal"},modal}}};
    const ZDynamicObject wrapper{TArray<ZDynamicObject>{action}};
    const ZDynamicObject twice{TArray<ZDynamicObject>{action,action}};
    const ZDynamicObject callback{Fields{{{"accept"},action}}};
    const ZDynamicObject nested{Fields{{{"show-modal"},{Fields{{{"config"},config},{{"onbutton"},action}}}}}};
    const auto other=page==Surface::Hub?Surface::Pause:Surface::Hub;
    const ZDynamicObject direct{Fields{{{"show-modal"},config}}};
    const ZDynamicObject unsafe{Fields{{{"view"},{ZString{"menu3.modal.ModalDialogGeneric"}}},
        {{"id"},{ZString{id}}},{{"onbutton"},action}}};
    for (auto object:{&action,&wrapper,&modal,&config,&direct}) {
        auto result=ReadTile(PageActionView{object},page);
        if (!result || result->action!=expected || !result->address.empty() ||
            ReadTile(PageActionView{object},Surface::Closed) || ReadTile(PageActionView{object},other)) return false;
    }
    for (auto object:{&twice,&callback,&nested,&unsafe})
        if (ReadTile(PageActionView{object},page)) return false;
    std::string name=id;
    name[name.find('.')]='_';
    const ZDynamicObject pin{Fields{{{"name"},{ZString{name}}}}};
    const ZDynamicObject click{Fields{{{"fire-page-pin"},pin}}};
    const ZDynamicObject list{TArray<ZDynamicObject>{click}};
    const ZDynamicObject multi{TArray<ZDynamicObject>{click,click}};
    for (auto object:{&pin,&click,&list}) {
        auto result=ReadTile(PageActionView{object},page);
        if (!result || result->action!=expected || ReadTile(PageActionView{object},other) ||
            ReadTile(PageActionView{object},Surface::Closed)) return false;
    }
    if (ReadTile(PageActionView{&multi},page)) return false;
    const auto signal=Signal(PageId(name));
    return signal && signal->page==page && signal->action==expected;
}
}

int main(int argc,char**) {
    const bool pause=argc==2;
    using namespace coop::hub;
    const std::string prefix=pause?"WocP29Pause.":"WocP29Hub.";
    const Surface surface=pause?Surface::Pause:Surface::Hub;
    if (!Typed(prefix+"host",surface,Action::Host) || !Typed(prefix+"join",surface,Action::OpenJoin) ||
        !Typed(prefix+"addbot",surface,Action::AddBot) || !Typed(prefix+"removebot",surface,Action::RemoveBot) ||
        !Typed(prefix+"play",surface,Action::Play) || !Typed(prefix+"settings",surface,Action::Settings) ||
        !Typed(prefix+"controls",surface,Action::Controls) || !Typed(prefix+"mission",surface,Action::Mission)) return 10;
    std::string line;
    unsigned submitted=0,ignored=0;
    while (std::getline(std::cin,line)) {
        const auto cut=line.find(' ');
        if (cut==line.npos) return 1;
        const auto key=line.substr(0,cut);
        const auto raw=line.substr(cut+1);
        auto parsed=Parse(raw,pause?Surface::Pause:Surface::Hub);
        if (Parse(raw,pause?Surface::Hub:Surface::Pause) || Parse(raw,Surface::Closed)) return 9;
        if (key=="ignore") {
            if (parsed) return 2;
            ++ignored;
            continue;
        }
        if (!parsed) return 3;
        Mailbox queue;
        if (pause) queue.Enter(Surface::Pause);
        queue.Post(*parsed,1);
        auto event=queue.Take();
        if (!event || queue.Take()) return 4;
        auto command=key;
        if (const auto sep=command.find('_');sep!=command.npos) command[sep]='.';
        const auto expected=key=="join"?std::optional<Request>(Request{Action::OpenJoin}):
            key=="lan"?std::optional<Request>(Request{Action::CopyLan}):Command(command);
        auto matches=[&](const auto& result) {
            return result && expected && result->action==expected->action &&
                result->setting==expected->setting && result->value==expected->value && result->address.empty();
        };
        if (!matches(event)) return 7;
        using Fields=TArray<SDynamicObjectKeyValuePair>;
        const std::string name=(pause?"WocP29Pause_":"WocP29Hub_")+key;
        const ZDynamicObject pin{Fields{{{"name"},{ZString{name}}}}};
        const ZDynamicObject click{Fields{{{"fire-page-pin"},pin}}};
        const ZDynamicObject built{Fields{{{"show-modal"},{Fields{{{"config"},pin},{{"onbutton"},click}}}}}};
        const auto* signal=Signal(PageId(name));
        if (!signal || signal->page!=surface || !matches(std::optional{signal->Make()}) ||
            !matches(ReadTile(PageActionView{&click},surface)) ||
            ReadTile(PageActionView{&built},surface)) return 11;
        ++submitted;
    }
    if (submitted!=162 || ignored!=199) return 8;
    std::cout<<"callbacks="<<submitted<<" ignored_wrappers="<<ignored<<" typed_leaves=27 pins=27\n";
}
