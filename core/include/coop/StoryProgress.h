#pragma once
#include <cstdint>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "DeviceProjection.h"

namespace coop::story {
// Only positive, mission-local facts enter the reliable device journal.
// A dialogue line, tracked objective, active area or preview is never a fact.
enum class Binding : uint8_t { None, Reveal, Milestone, Outcome, TeamStep, ScriptResult };
enum class State : uint8_t { Unknown, Clear, Set };
// Only stock outputs that confirm the interaction count as presentation evidence.
constexpr bool AccessReceipt(std::string_view output) {
    return output=="ItemGiven" || output=="ShownInvitation";
}

// The stock availability gate goes false after use. A mission's success
// flag has the opposite polarity. Both journal values mean "accepted".
constexpr State HandInValue(bool accepted,bool resultFlag) {
    return accepted==resultFlag ? State::Set : State::Clear;
}

// Only keys of locally bound, payload-free contract events enter this set.
struct ContractReceipts {
    std::unordered_set<uint64_t> delivered;
    std::vector<uint64_t> pending;
private:
    std::unordered_set<uint64_t> reported;
public:
    bool Reserve(uint64_t key) {
        if (!key) return false;
        reported.insert(key);
        return delivered.insert(key).second;
    }
    void Observe(uint64_t key) {
        if (!key) return;
        delivered.insert(key);
        if (reported.insert(key).second) pending.push_back(key);
    }
    void BeginAuthority(bool host) {
        pending.clear();
        reported.clear();
        if (host) {
            reported=delivered;
            pending.assign(delivered.begin(),delivered.end());
        }
    }
    void Restore(const std::vector<uint64_t>& saved) {
        pending.clear();
        delivered.clear();
        delivered.insert(saved.begin(),saved.end());
        reported=delivered;
    }
};

enum class WriteKind { None, Success, Receipt, Reset, Variable };

constexpr WriteKind ClassifyWrite(std::string_view output,std::string_view input) {
    if (input=="SetFalse") return WriteKind::Reset;
    if (input=="Toggle" || input=="SetValue") return WriteKind::Variable;
    if (input!="SetTrue") return WriteKind::None;
    if (AccessReceipt(output)) return WriteKind::Receipt;
    if (output=="OnDone" || output=="Completed" || output=="OnCompleted" || output=="OnSuccess")
        return WriteKind::Success;
    return WriteKind::None;
}

inline constexpr uint64_t GiveItemAvailable=0xACDF495297462231ull;
inline constexpr uint64_t GiveItemRoot=0x176901F6E40C1022ull;

enum class Terminal : uint8_t { None, Finished, Failed, Disabled };
// An outcome pin can identify success or failure without identifying the branch.
constexpr ProjectionResult CompareTerminal(Terminal expected, uint64_t expectedKey,
                                          Terminal observed, uint64_t observedKey) {
    if (observed == Terminal::None) return ProjectionResult::Unobservable;
    if (observed != expected) return ProjectionResult::Conflict;
    if (!expectedKey) return ProjectionResult::Confirmed;
    if (!observedKey) return ProjectionResult::Unobservable;
    return expectedKey == observedKey ? ProjectionResult::Confirmed : ProjectionResult::Conflict;
}
constexpr Terminal NativeTerminal(bool finished, bool failed, bool disabled) {
    if (int(finished)+int(failed)+int(disabled)!=1) return Terminal::None;
    if (disabled) return Terminal::Disabled;
    return failed ? Terminal::Failed : Terminal::Finished;
}
constexpr uint64_t Unlocked=0x25848D6C2CD1A7CDull;
constexpr uint64_t RevealOutput=0x78F2E47DD07A655Aull, PreviouslyRevealed=0x1CC8A242D9C1DFA3ull;
constexpr State RevealValue(State mission,State profile) {
    if (mission==State::Set || profile==State::Set) return State::Set;
    return mission==State::Clear && profile==State::Clear ? State::Clear : State::Unknown;
}
constexpr uint64_t MainIntel=0xD6041ACF16FF9604ull;
constexpr uint64_t Opportunity=0xCFB69DAE195082F7ull;
constexpr uint64_t CompletedOnce=0x6C0BF832238BA9BDull;
constexpr uint64_t CompletionPermanent=0xDE124E6FE2910ED1ull;
constexpr uint64_t UnlockSource=0x4B281F9344171303ull, CompletionSource=0x7CA02802F4029756ull;
constexpr uint64_t CompletedOutput=0x5148CEA676D83388ull, PermanentPath=0x1FFEFF1A7541B4B5ull;
constexpr uint64_t ConditionsAndUnlocked=0x66282060B6EEFE0Full;

// These identifiers belong to the stock stage templates, not individual
// maps. Failure, disabled, tracker and area predicates use different nodes.
constexpr uint64_t StageOpen=0xADCFA59955A6BCF8ull, StageDone=0xAB5B526C4CD8B707ull;
constexpr uint64_t TempOpen=0x3FABED09A54C2FAAull, TempDone=0x977C89769F68DA77ull;
constexpr uint64_t GraveGuide=0x3FA55A0D02630606ull;
constexpr uint64_t GraveIntro=0x71464877B6C93E75ull;
constexpr uint64_t GraveRequest=0x27DC5FA32574B964ull;
constexpr uint64_t GraveStarted=0xC584F5DDA7D54B62ull;
constexpr uint64_t GraveSetter=0xDCC58908696FA5E9ull;
constexpr uint64_t CourierStage=0x2822F910DECF2D0Cull;
// The two legacy stage layouts have separate unlock and completion gates.
constexpr uint64_t DependentGate(uint64_t input) {
    switch (input) {
        case 0x7A3CF89D6F4FFD61ull: return StageDone;
        case 0x8F7F67608FD39DC9ull: return StageOpen;
        case 0x8EB9CE6306A06530ull: return TempDone;
        case 0x2DD21F9CFE34FAB2ull: return TempOpen;
        case UnlockSource: case CompletionSource: return CompletedOnce;
        default: return 0;
    }
}
// Only the ALL operator proves that every child contributed a positive fact.
constexpr bool BooleanEvaluation(std::string_view type,int evaluation,int expected) {
    return evaluation==expected && (type=="ZValueBool_Operation.EEvaluationType" ||
        type=="ZValueBool_Operation_Signal.EEvaluationType" ||
        type=="ZValueBool_OperationRecalc.EEvaluationType" ||
        type=="ZUpdateableBoolOperation.EEvaluationType" ||
        type=="ZValueBool_Operation::EEvaluationType" ||
        type=="ZValueBool_Operation_Signal::EEvaluationType" ||
        type=="ZValueBool_OperationRecalc::EEvaluationType" ||
        type=="ZUpdateableBoolOperation::EEvaluationType");
}
constexpr bool AllInputs(std::string_view type,int evaluation) {
    return BooleanEvaluation(type,evaluation,0);
}
// A stock Completed output is Current OR (Permanent AND CompletedOnce).
// An unreadable current input does not invalidate a positive permanent witness.
constexpr State CompletedValue(State current,State permanent,State completedOnce) {
    if (current==State::Set || (permanent==State::Set && completedOnce==State::Set)) return State::Set;
    if (current==State::Clear && (permanent==State::Clear || completedOnce==State::Clear)) return State::Clear;
    return State::Unknown;
}
enum class Stage : uint8_t { None, Open, Done };
constexpr Stage StageOf(uint64_t id) {
    if (id==StageOpen || id==TempOpen) return Stage::Open;
    if (id==StageDone || id==TempDone) return Stage::Done;
    return Stage::None;
}
// The PC already wearing the outfit may never see a fresh condition edge
// when the other player discovers the guide. Match the native kit name,
// not the translated text, NPC label, or a string supplied in a packet.
constexpr bool CourierReady(bool unlocked,bool completed,std::string_view kit) {
    return unlocked && !completed &&
        (kit=="Sapienza_Worker_Delivery" || kit.starts_with("Sapienza_Worker_Delivery_M_"));
}
constexpr bool Principal(uint64_t id) {
    return id==0xE03979AB2A7BC928ull || id==0xDC62A88BDD136BD7ull;
}
// In Hokkaido's facial treatment story a regular StageTemp instance
// appears in the failure array. Also check live failure links at bind time.
constexpr bool PositiveStage(uint64_t group,uint64_t parent,bool failureLink) {
    return !failureLink && parent!=((group^0x3D685A130E224E54ull)*0x100000001B3ull+0x9E3779B97F4A7C15ull);
}
// Additional mission-script results, upstream of the objective tracker.
// Checked against Completed references and OnDone -> SetTrue edges.
// A conversation with several endings has separate keys for its alternatives.
// These are sub-entity IDs, never network addresses. The actual replicated
// key includes the brick and full instance path on both peers.
constexpr bool Outcome(uint64_t id) noexcept {
    switch (id) {
        case GraveIntro: // Sapienza, delivery revealed
        case 0x767680A5486DD0E4ull: // butler conversation complete
        case 0x48257DD0A70EC93Bull: // guide, flowers placed
        case 0xE3408CC717BF7110ull: // scene, flowers placed
        case GraveStarted:          // native Silvio loop entered GRAVE
        case 0x48F06E98E20AC781ull: // chef conversation
        case 0xF726C9D627ABDC66ull: // Haven, letter picked up
        case 0x65DAFAB2F900DB38ull: // first call concluded
        case 0xFB50D76DC587C57Full: // restaurant conversation concluded
        case 0x7881F62ABFF32C37ull: // subsequent call
        case 0x15C3D34B4EBE4E28ull: // same objective, in person
        case 0xC3B49AD6B01B0626ull: // receptionist let the player in
        case 0x1F7F1EBC7D437A74ull: // butler
        case 0x9036C06A4802D505ull: // doctor conversation
        case 0xD54C908AAAEF9AE9ull: // keys conversation
        case 0x32A4A57FE1BF64D1ull: // invitation
        case 0x0CAD3ED80DABCEDEull: // Dubai photo conversation
        case 0xF1FAE507C142B8F5ull: // Mendoza briefing
        case 0x2A2B404891E380EEull: // Chongqing interview
            return true;
        default: return false;
    }
}

constexpr bool Eligible(Binding binding,State permanent) noexcept {
    return binding==Binding::ScriptResult || binding==Binding::Outcome || binding==Binding::Reveal || binding==Binding::TeamStep ||
           (binding==Binding::Milestone && permanent==State::Set);
}
constexpr bool Publish(Binding binding,State permanent,State current,bool confirmed,bool shared) noexcept {
    return !shared && Eligible(binding,permanent) && (current==State::Set ||
        (current==State::Unknown && confirmed));
}

// A verified local false can be retried if the scene was still starting.
// An unobservable setter is fired once only, never on a timer.
struct RouteRequest {
    bool wanted=false;
    bool accepted=false;
    bool tried=false;
    double next=0.;
    void Observe() { accepted=true; }
    bool ShouldSend(double now,State request,State started) {
        if (request==State::Set || started==State::Set) Observe();
        if (!wanted || accepted || now<next || (tried && request==State::Unknown)) return false;
        tried=true;
        next=now+3.;
        return true;
    }
};

// Only an observed clear, instance-specific terminal gate may be signalled again.
struct TerminalDelivery {
    unsigned attempts=0;
    double next=0.;
    bool retired=false;
    bool Write(double now,State gate) {
        if (gate!=State::Clear || attempts>=3) retired=true;
        if (retired || now<next) return false;
        ++attempts;
        next=now+attempts*.5;
        return true;
    }
};

struct Delivery {
    unsigned attempts=0;
    double next=0.;
    bool pending=false;
    void Begin() { attempts=0; next=0.; pending=true; }
    bool Due(double now) const { return pending && now>=next; }
    void Sent(double now,State after) {
        ++attempts;
        pending=after==State::Clear;
        next=now+(attempts<4 ? .25*attempts : 4.0);
    }
};
}
