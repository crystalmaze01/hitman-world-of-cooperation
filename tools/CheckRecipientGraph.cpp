// Consume sanitized local indices from CheckHandIns.py --responses.
// This checks topology. The runtime adapter additionally reads the enum,
// live boolean values and the actual available gate of this instance.
#include "coop/RecipientGraph.h"
#include <fstream>
#include <iostream>
#include <set>
#include <string>
#include <tuple>

int main(int argc,char** argv) {
    if (argc!=2) return 2;
    std::ifstream input(argv[1]);
    if (!input) return 3;
    coop::story::RecipientGraph links;
    std::set<int> gates,leaves;
    std::set<std::pair<int,int>> proxies;
    int direct=0,distinct=0;
    std::set<std::tuple<int,int,int>> pairs;
    int count=0,templates=0;
    std::string key,kind;
    auto finish=[&] {
        int matches=0;
        for (auto path:links.Paths()) {
            if (!gates.contains(path.giver)) continue;
            if (path.proxy>=0) {
                if (!proxies.contains({path.proxy,path.drama}) || !leaves.contains(path.receipt)) continue;
                ++direct;
                const bool durable=path.response>=0 && leaves.contains(path.response);
                if (durable) ++distinct;
                std::cout << key << " proxy with distinct result=" << durable << '\n';
                continue;
            }
            const auto [a,b]=std::minmax(path.receipt,path.response);
            if (std::any_of(links.joins.begin(),links.joins.end(),
                            [&](int i){ return pairs.contains({i,a,b}); })) ++matches;
        }
        if (matches) {
            ++templates;
            count+=matches;
            std::cout << key << " direct recipient joins=" << matches << '\n';
        }
        gates.clear(); pairs.clear(); leaves.clear(); proxies.clear(); links={};
    };
    while (input>>kind) {
        int a,b,i,plain;
        std::string from,to;
        if (kind=="graph") { finish(); input>>key; }
        else if (kind=="give") { input>>i; if (input) gates.insert(i); }
        else if (kind=="join") { input>>i>>a>>b; if (input) pairs.emplace(i,std::min(a,b),std::max(a,b)); }
        else if (kind=="bool") { input>>i; if (input) leaves.insert(i); }
        else if (kind=="proxy") { input>>a>>b; if (input) proxies.emplace(a,b); }
        else if (kind=="forward") {
            input>>a>>b>>from>>to>>plain;
            if (input) links.Forward(a,b,from,to,plain!=0);
        }
        else if (kind=="pin") {
            input>>a>>b>>from>>to>>plain;
            if (input) links.Observe(a,b,from,to,plain!=0);
        } else return 4;
        if (!input) return 5;
    }
    finish();
    if (templates<2 || count<4 || direct<3 || distinct<1) return 1;
    std::cout << "PASS proxy topology, proxies=" << direct << " aliases=" << distinct << '\n';
    std::cout << "PASS recipient topology, graphs=" << templates << " branches=" << count << '\n';
}
