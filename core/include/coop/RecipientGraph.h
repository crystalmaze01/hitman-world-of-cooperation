#pragma once
#include <algorithm>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace coop::story {
// Topology only. Never replay a Start, OnDone or Done pin. After discovery
// the adapter verifies the native ALL operands or the original situation
// behind a proxy, as well as a real give gate and the same receipt leaf.
struct RecipientPath {
    int giver, receipt, response, conversation;
    int proxy=-1, drama=-1; // direct OnDone -> Done, response may be absent
};
class RecipientGraph {
    struct Edge { int from,to; };
    std::unordered_map<int,int> starts,writes;
    std::vector<Edge> receipts,results,ends;
    struct Export { int from,to; std::string source,alias; bool plain; };
    struct Writer { int from,to; std::string pin; };
    std::vector<Export> exports;
    std::vector<Writer> setters;
    int Destination(const Export& e) const {
        int result=-1;
        for (const auto& w:setters) {
            if (w.from!=e.to || w.pin!=e.alias) continue;
            if (result!=-1 || writes.at(w.to)!=e.to) return -1;
            result=w.to;
        }
        return result;
    }
    static void Unique(std::unordered_map<int,int>& map,int target,int source) {
        if (!map.try_emplace(target,source).second) map.at(target)=-1;
    }
public:
    std::vector<int> joins;
    void Forward(int source,int target,std::string_view output,std::string_view alias,bool plain) {
        if (source<0 || target<0 || source==target || alias.empty()) return;
        exports.push_back({source,target,std::string(output),std::string(alias),plain});
    }
    void Observe(int source,int target,std::string_view output,std::string_view input,bool plain) {
        if (source<0 || target<0 || source==target) return;
        if (input=="Start") {
            Unique(starts,target,plain && output=="ItemGiven" ? source : -1);
        } else if (input=="SetTrue") {
            Unique(writes,target,plain ? source : -1);
            if (plain) setters.push_back({source,target,std::string(output)});
            if (plain && output=="ItemGiven") receipts.push_back({source,target});
            if (plain && output=="OnDone") results.push_back({source,target});
        } else if (input=="Toggle" || input=="SetFalse" || input=="SetValue") {
            Unique(writes,target,-1);
        } else if (plain && input=="Done" && output=="OnTrue") joins.push_back(source);
        else if (plain && input=="Done" && output=="OnDone") ends.push_back({source,target});
    }
    std::vector<RecipientPath> Paths() const {
        std::vector<RecipientPath> paths;
        for (const auto& result:results) {
            const auto start=starts.find(result.from);
            if (start==starts.end() || start->second<0 || writes.at(result.to)!=result.from) continue;
            for (const auto& receipt:receipts) {
                if (start->second==receipt.from && writes.at(receipt.to)==receipt.from &&
                    receipt.to!=result.to && receipt.to!=result.from && result.to!=receipt.from)
                    paths.push_back({receipt.from,receipt.to,result.to,result.from});
            }
        }
        // Some situations expose the original ItemGiven and a separately
        // named OnDone result through the parent. The proxy also accepts
        // timeout/cancel paths. Done alone carries no durable success.
        for (const auto& end:ends) {
            const auto start=starts.find(end.from);
            if (start==starts.end() || start->second<0 ||
                std::count_if(ends.begin(),ends.end(),[&](auto e){return e.from==end.from;})!=1) continue;
            for (const auto& grant:exports) {
                if (!grant.plain || grant.from!=start->second || grant.source!="ItemGiven" ||
                    (grant.alias!="ItemGiven" && grant.alias!="ShownInvitation")) continue;
                if (std::any_of(exports.begin(),exports.end(),[&](const auto& e){
                    return e.to==grant.to && e.alias==grant.alias && (!e.plain || e.source!="ItemGiven");
                })) continue;
                const int receipt=Destination(grant);
                if (receipt<0) continue;
                int response=-1;
                for (const auto& e:exports) {
                    if (!e.plain || e.from!=end.from || e.to!=grant.to || e.source!="OnDone" ||
                        e.alias==grant.alias || e.alias=="OnDone") continue;
                    const int target=Destination(e);
                    if (target<0 || target==receipt) continue;
                    if (response>=0 || std::count_if(exports.begin(),exports.end(),[&](const auto& x){
                        return x.to==e.to && x.alias==e.alias;
                    })!=1) { response=-1; break; }
                    response=target;
                }
                paths.push_back({grant.from,receipt,response,end.from,end.to,grant.to});
            }
        }
        return paths;
    }
};
}
