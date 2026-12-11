#include "../room_pairs/ranking_search.h"

struct ArrivalSearch : RankingSearch {
    using RankingSearch::RankingSearch;
    using Key=pair<string,string>;
    struct Group {
        vector<int> members;
        int source=-1;
        bool pinned=false;
    };
    vector<map<Key,Group>> cohorts;
    vector<vector<int>> spare,population,extended;
    int windows=0,packed=0,improved=0,closest=100000000;
    vector<Step> bestSteps;
    int best=0;
    struct Alternative {int delta,l,u,block; Key key; vector<Step> steps;};
    vector<Alternative> alternatives;
    void prepare() {
        int h=years.size(),nb=c.blocks.size();cohorts.resize(h);
        spare.assign(h,vector<int>(nb));population=spare;extended=spare;
        vector<string> department;for(const auto& p:c.students)department.push_back(p.department);
        for(int t=0;t<h;++t) {
            const auto& data=c.input.at("years")[t];const auto& y=years[t];
            for(auto it=data.at("transfers").begin();it!=data.at("transfers").end();++it)
                department[c.studentId.at(it.key())]=it.value().get<string>();
            for(int i=0;i<(int)c.students.size();++i) {
                int r=y.room[i];if(r<0)continue;int b=c.rooms[r].block;
                Key key={department[i],c.students[i].gender};
                auto& g=cohorts[t][key];
                if(g.members.empty())g.source=b;
                if(g.source!=b || data.at("fixed").contains(c.students[i].id))g.pinned=true;
                g.members.push_back(i);++population[t][b];extended[t][b]+=y.year>=c.students[i].first+4;
            }
            for(auto& e:cohorts[t]) {
                const auto& pins=data.at("pinned_blocks");
                if(pins.contains(e.first.first) && pins.at(e.first.first).contains(e.first.second))e.second.pinned=true;
            }
            for(const auto& team:data.at("roommate_groups")) {
                set<Key> linked;
                for(string id:team){int i=c.studentId.at(id);linked.insert({department[i],c.students[i].gender});}
                if(linked.size()>1)for(auto key:linked)cohorts[t][key].pinned=true;
            }
            for(int b=0;b<nb;++b)for(int r:blockRooms[b])spare[t][b]+=y.beds[r]-int(y.people[r].size());
        }
    }
    // Score terms depending only on the buildings. Every cohort retains one
    // building, so its department-floor normalization is unchanged.
    int sitePrice(int t,const Key& key,const Group& g,int b) const {
        const auto& y=c.input.at("years")[t];const auto& w=c.input.at("weights");
        int price=0,ext=0;
        for(int i:g.members) {
            const string& id=c.students[i].id;ext+=years[t].year>=c.students[i].first+4;
            const auto& requests=y.at("building_requests");
            if(requests.contains(id)) {
                const auto& q=requests.at(id);const auto& choices=q.at("blocks");
                auto misses=[&](int block){return find(choices.begin(),choices.end(),c.blocks[block].id)==choices.end();};
                price+=w.at("unmet_request").get<int>()*q.at("priority").get<int>()*(misses(b)-misses(g.source));
            }
        }
        int n=g.members.size();
        const auto& prefs=y.at("preferred_blocks");
        if(prefs.contains(key.first) && prefs.at(key.first).contains(key.second)) {
            string wanted=prefs.at(key.first).at(key.second);
            price+=n*w.at("outside_preferred").get<int>()*((wanted!=c.blocks[b].id)-(wanted!=c.blocks[g.source].id));
        }
        for(int x:{g.source,b}) {
            string id=c.blocks[x].id;int sign=x==b?1:-1;
            int standby=y.at("standby_beds").at(id).get<int>()-spare[t][x];
            int reserve=y.at("reserve").at(id).get<int>()-spare[t][x]-extended[t][x];
            price+=w.at("standby_shortfall").get<int>()*(max(0,standby+sign*n)-max(0,standby));
            price+=w.at("reserve_shortfall").get<int>()*(max(0,reserve+sign*(n-ext))-max(0,reserve));
            if(c.input.at("buildings").at(id).at("temporary").get<bool>())
                price+=w.at("temporary_block_year").get<int>()*((population[t][x]+sign*n>0)-(population[t][x]>0));
        }
        return price;
    }
    bool align(int t,int l,int u,const Group& g,int b,bool reverse,bool intake,vector<Step>& steps) {
        const auto& y=years[t];map<int,vector<int>> byRoom;
        for(int i:g.members)byRoom[y.room[i]].push_back(i);
        vector<vector<int>> units;for(auto& e:byRoom)units.push_back(e.second);
        auto sortKey=[&](const vector<int>& ids){
            int r=y.room[ids.front()],rank=(int)c.students.size();
            if(intake)for(int i:ids)if(c.students[i].first==y.year)rank=min(rank,i);
            return make_tuple(rank,floor[r],c.rooms[r].position);
        };
        stable_sort(units.begin(),units.end(),[&](const vector<int>& x,const vector<int>& z){return sortKey(x)<sortKey(z);});
        vector<int> doors;
        for(int r:blockRooms[b]) if((int)y.people[r].size()<y.beds[r])doors.push_back(r);
        sort(doors.begin(),doors.end(),[&](int a,int z){return make_pair(floor[a],c.rooms[a].position)<make_pair(floor[z],c.rooms[z].position);});
        int n=units.size(),m=doors.size(),inf=100000000;if(n>m)return false;
        // Match an ordered list of existing roommate groups to actual doors.
        // Skipping a door is allowed. An adjacent pair can keep an intake link.
        vector<vector<int>> parent(n,vector<int>(m,-1));vector<int> dp(m,inf);
        for(int k=0;k<n;++k) {
            vector<int> next(m,inf);int links=0;
            if(k)for(int i:units[k-1])for(int j:units[k])links+=y.nextId[i]==j;
            int global=-1,local=-1;
            for(int p=0;p<m;++p) {
                int r=doors[p];
                if(!p || floor[doors[p-1]]!=floor[r])local=-1;
                if(p && k){
                    if(global<0 || dp[p-1]<dp[global])global=p-1;
                    if(floor[r]==floor[doors[p-1]] && (local<0 || dp[p-1]<dp[local]))local=p-1;
                }
                if(y.people[r].size()+units[k].size()>(size_t)y.beds[r])continue;
                int travel=0;
                for(int i:units[k]) {
                    if(c.students[i].access && !c.rooms[r].access){travel=inf;break;}
                    int a=t?years[t-1].room[i]:previous[i];
                    int z=t+1<(int)years.size()?years[t+1].room[i]:-1;
                    if((!reverse || t==l) && a>=0 && r!=a)
                        travel+=moveW+(!y.transfer[i] && y.beds[a]>0)*openW;
                    if((reverse || t==u) && z>=0 && r!=z)
                        travel+=moveW+(!years[t+1].transfer[i] && years[t+1].beds[r]>0)*openW;
                    if(y.offered[i]>=0 && y.offered[i]!=r)travel+=offerW;
                }
                if(travel>=inf)continue;
                // Existing target residents contribute to the compatibility cost.
                auto& row=years[t];auto occupants=row.people[r];vector<int> original;
                for(int i:units[k]){original.push_back(row.room[i]);row.room[i]=r;row.people[r].push_back(i);}
                for(int i:row.people[r])travel+=wishCost(t,i);
                for(int i:occupants)travel-=row.wish[i];
                row.people[r]=occupants;
                for(int j=0;j<(int)units[k].size();++j)row.room[units[k][j]]=original[j];
                if(!k){next[p]=travel+floorW;continue;}
                int cost=inf,prior=-1;
                for(int j:{global,local,p-1})if(j>=0 && dp[j]<inf) {
                    int v=dp[j]+(floor[r]!=floor[doors[j]])*floorW+links*edge(doors[j],r);
                    if(v<cost){cost=v;prior=j;}
                }
                if(prior>=0){next[p]=cost+travel;parent[k][p]=prior;}
            }
            dp.swap(next);
        }
        int p=min_element(dp.begin(),dp.end())-dp.begin();if(dp[p]>=inf)return false;
        for(int k=n-1;k>=0;--k) {
            for(int i:units[k]){int a=y.room[i];steps.push_back({t,i,-1,a,doors[p]});edit(t,i,-1,doors[p]);}
            p=parent[k][p];
        }
        return true;
    }
    void probe(int l,int u,const Key& key,int b,int fee) {
        ++windows;
        for(int mode=0;mode<4;++mode) {
            bool reverse=mode&1;vector<Step> steps;bool ok=true;
            for(int j=0;j<=u-l && ok;++j) {
                int t=reverse?u-j:l+j;ok=align(t,l,u,cohorts[t].at(key),b,reverse,mode>=2,steps);
            }
            for(auto it=steps.rbegin();it!=steps.rend();++it)edit(it->t,it->i,-1,it->a);
            if(!ok)continue;
            int delta=trySteps(steps,false)+fee;
            if(delta>1000000)continue;
            ++packed;closest=min(closest,delta);
            if(delta<best){best=delta;bestSteps=steps;}
            bool same=false;
            for(auto& a:alternatives) if(a.key==key && a.block==b && a.l==l && a.u==u) {
                if(delta<a.delta)a={delta,l,u,b,key,steps};
                same=true;break;
            }
            if(!same)alternatives.push_back({delta,l,u,b,key,steps});
            stable_sort(alternatives.begin(),alternatives.end(),[](const Alternative& a,const Alternative& b){return a.delta<b.delta;});
            if(alternatives.size()>6)alternatives.pop_back();
        }
    }
    void run(Json& plan,const string& out) {
        prepare();int h=years.size();
        for(int l=0;l<h;++l)for(const auto& e:cohorts[l]) {
            const Key& key=e.first;const Group& g=e.second;if(g.pinned)continue;
            vector<int> retained(c.blocks.size());
            for(int i:g.members) {
                int old=l?years[l-1].room[i]:previous[i];
                if(old>=0 && !years[l].transfer[i] && years[l].beds[old])++retained[c.rooms[old].block];
            }
            for(int b=0;b<(int)c.blocks.size();++b) {
                if(b==g.source || c.blocks[b].gender!=key.second || retained[b]<retained[g.source])continue;
                int fee=0;
                for(int u=l;u<h;++u) {
                    auto it=cohorts[u].find(key);if(it==cohorts[u].end())break;
                    const Group& row=it->second;const auto& data=c.input.at("years")[u];
                    if(row.pinned || row.source==b || (int)row.members.size()>spare[u][b]-data.at("minimum_vacancy").at(c.blocks[b].id).get<int>())break;
                    fee+=sitePrice(u,key,row,b);probe(l,u,key,b,fee);
                }
            }
        }
        for(int k=0;k<(int)alternatives.size();++k) {
            const auto& a=alternatives[k];Json candidate=plan;
            for(auto s:a.steps)candidate["years"][s.t]["placements"][c.students[s.i].id]=c.rooms[s.b].id;
            ofstream file(out+"."+to_string(k));file<<candidate.dump();
            cerr<<"alternative "<<k<<" delta="<<a.delta<<" "<<a.key.first<<" "<<a.key.second<<" "<<c.blocks[a.block].id<<" "<<a.l<<".."<<a.u<<"\n";
        }
        if(!bestSteps.empty()) {
            // The building terms can make a room-level increase worthwhile.
            for(const auto& s:bestSteps)plan["years"][s.t]["placements"][c.students[s.i].id]=c.rooms[s.b].id;
            RankingSearch check(c,plan,0);if(check.totalLoss()!=totalLoss()+best)throw runtime_error("Site score mismatch");
        }
        cerr<<"site windows="<<windows<<" feasible layouts="<<packed<<" closest delta="<<closest<<" best delta="<<best<<"\n";
    }
};

// Reassign a small set of uninterrupted stays among three doors on a floor.
// Enumerate feasible room rosters once. A partition can then be priced with
// three table lookups before checking finalists against the full objective.
struct RosterSearch : RankingSearch {
    using RankingSearch::RankingSearch;
    int regions=0,accepted=0;
    struct Finalist {int estimate,first,second;};
    void solve(int l,int u,vector<int> doors) {
        vector<int> ids;
        for(int r:doors) {
            vector<pair<int,int>> choices;
            for(int i:years[l].people[r]) {
                bool stable=true;int priority=0;
                for(int t=l;t<=u;++t){
                    const auto& y=years[t];stable &= y.room[i]==r && !y.locked[i];
                    priority+=y.wish[i]+(y.unhappy[i] && unhappyYears[i]>1)*unhappyW;
                }
                if(!stable) continue;
                int old=l?years[l-1].room[i]:previous[i],next=u+1<(int)years.size()?years[u+1].room[i]:-1;
                if(old!=r && next!=r)priority+=openW;
                choices.push_back({priority,i});
            }
            shuffle(choices.begin(),choices.end(),rng);
            stable_sort(choices.begin(),choices.end(),[](pair<int,int> x,pair<int,int> z){return x.first>z.first;});
            for(int k=0;k<min(3,(int)choices.size());++k)ids.push_back(choices[k].second);
        }
        int n=ids.size();if(n<3)return;
        ++regions;
        int M=1<<n,all=M-1,inf=10000000;vector<int> source(n),original(3),outside(n);
        for(int k=0;k<n;++k){
            int i=ids[k];source[k]=years[l].room[i];
            original[find(doors.begin(),doors.end(),source[k])-doors.begin()]|=1<<k;
            outside[k]=unhappyYears[i];
            for(int t=l;t<=u;++t)outside[k]-=years[t].unhappy[i];
        }
        vector<vector<int>> price(3,vector<int>(M,inf));
        for(int z=0;z<3;++z) {
            int r=doors[z],slots=n,eligible=all;
            vector<vector<int>> saved(u-l+1),fixed(u-l+1);map<int,int> priorBad;
            for(int t=l;t<=u;++t) {
                saved[t-l]=years[t].people[r];
                for(int i:saved[t-l])if(find(ids.begin(),ids.end(),i)==ids.end()){
                    fixed[t-l].push_back(i);
                    if(!priorBad.count(i))priorBad[i]=unhappyYears[i];
                    priorBad[i]-=years[t].unhappy[i];
                }
                slots=min(slots,years[t].beds[r]-(int)fixed[t-l].size());
            }
            vector<int> unary(n);
            for(int k=0;k<n;++k) {
                int i=ids[k];
                if(c.students[i].access && !c.rooms[r].access){eligible^=1<<k;continue;}
                auto path=itinerary(i);vector<int> before(years.size()),after(years.size());
                int old=itineraryCost(i,path,before);
                for(int t=l;t<=u;++t)path[t]=r;
                int cost=itineraryCost(i,path,after);
                if(cost>=inf){eligible^=1<<k;continue;}
                unary[k]=cost-old;
                for(int t=l;t<=min(u+1,(int)years.size()-1);++t){
                    int excess=years[t].moves-years[t].budget;
                    unary[k]+=overloadW*(max(0,excess+after[t]-before[t])-max(0,excess));
                }
                for(int t=l;t<=u;++t){
                    const auto& y=years[t];unary[k]+=offerW*(y.offered[i]>=0 && y.offered[i]!=r);
                    for(int j:peers[i])if(y.room[j]>=0 && find(ids.begin(),ids.end(),j)==ids.end()){
                        int q=y.room[j];unary[k]+=peerW*((c.rooms[q].block!=c.rooms[r].block)+(floor[q]!=floor[r])+(suite[q]!=suite[r]));
                    }
                    int j=y.prevId[i];if(j>=0 && find(ids.begin(),ids.end(),j)==ids.end())unary[k]+=edge(y.room[j],r);
                    j=y.nextId[i];if(j>=0 && find(ids.begin(),ids.end(),j)==ids.end())unary[k]+=edge(r,y.room[j]);
                }
            }
            for(int m=0;m<M;++m) {
                if((m&eligible)!=m || __builtin_popcount((unsigned)m)>slots)continue;
                int cost=0;map<int,int> bad=priorBad;
                for(int k=0;k<n;++k)if(m&(1<<k)){bad[ids[k]]=outside[k];cost+=unary[k];}
                for(int t=l;t<=u;++t) {
                    auto& y=years[t];y.people[r]=fixed[t-l];
                    for(int k=0;k<n;++k)if(m&(1<<k)){y.people[r].push_back(ids[k]);y.room[ids[k]]=r;}
                }
                for(int t=l;t<=u;++t)for(int i:years[t].people[r]){
                    bool missed=false;cost+=wishCost(t,i,&missed);bad[i]+=missed;
                }
                for(auto e:bad){
                    // Outside-year charges for mobile residents are constants;
                    // only one room in each partition prices each such resident.
                    cost+=unhappyW*max(0,e.second-1);
                }
                for(int t=l;t<=u;++t){
                    auto& y=years[t];int b=c.rooms[r].block;
                    if(y.beds[r]>=3){
                        int lost=(int)saved[t-l].empty()-(int)y.people[r].empty();
                        int gap=y.readyTarget[b]-y.ready[b];cost+=readyW*(max(0,gap+lost)-max(0,gap));
                    }
                    y.people[r]=saved[t-l];
                    for(int k=0;k<n;++k)if(m&(1<<k))y.room[ids[k]]=source[k];
                }
                price[z][m]=cost;
            }
        }
        vector<vector<int>> links(n,vector<int>(n)),friends=links;
        for(int k=0;k<n;++k)for(int j=0;j<n;++j)for(int t=l;t<=u;++t) {
            links[k][j]+=years[t].nextId[ids[k]]==ids[j];
            if(k<j && find(peers[ids[k]].begin(),peers[ids[k]].end(),ids[j])!=peers[ids[k]].end())++friends[k][j];
        }
        // For two occupants sent to different rooms, add their mutual edges
        // exactly. Edges inside the same door cost zero.
        vector<Finalist> shortlist;
        for(int a=0;a<M;++a)if(price[0][a]<inf) {
            int rest=all^a;
            for(int b=rest;;b=(b-1)&rest) {
                int m=rest^b;
                if(price[1][b]<inf && price[2][m]<inf && (a!=original[0] || b!=original[1])){
                    int cost=price[0][a]+price[1][b]+price[2][m];
                    if(shortlist.size()<5 || cost<=shortlist.back().estimate) {
                        for(int k=0;k<n;++k)for(int j=k+1;j<n;++j){
                            int x=(a>>k&1)?0:(b>>k&1)?1:2, y=(a>>j&1)?0:(b>>j&1)?1:2;
                            if(x==y)continue;
                            cost+=links[k][j]*edge(doors[x],doors[y])+links[j][k]*edge(doors[y],doors[x]);
                            cost+=friends[k][j]*peerW*(suite[doors[x]]!=suite[doors[y]]);
                        }
                        if(shortlist.size()<5 || cost<shortlist.back().estimate){
                            Finalist f={cost,a,b};auto pos=upper_bound(shortlist.begin(),shortlist.end(),cost,[](int v,Finalist x){return v<x.estimate;});
                            shortlist.insert(pos,f);if(shortlist.size()>5)shortlist.pop_back();
                        }
                    }
                }
                if(!b)break;
            }
        }
        int best=0;vector<Step> winner;
        for(auto f:shortlist) {
            vector<Step> steps;
            for(int k=0;k<n;++k){int r=doors[(f.first>>k&1)?0:(f.second>>k&1)?1:2];
                if(r!=source[k])for(int t=l;t<=u;++t)steps.push_back({t,ids[k],-1,source[k],r});
            }
            int delta=trySteps(steps,false);
            if(delta<best){best=delta;winner=steps;}
        }
        if(best<0){trySteps(winner);++accepted;}
    }
    void run(Json& plan,int passes) {
        int h=years.size();map<int,vector<int>> levels;
        for(int r=0;r<(int)c.rooms.size();++r)levels[floor[r]].push_back(r);
        for(int pass=0;pass<passes;++pass) {
            int before=change;
            for(int t=0;t<h;++t)for(auto& e:levels) {
                const auto& y=years[t];vector<int> rooms;
                for(int r:e.second)if(y.beds[r] && !y.people[r].empty())rooms.push_back(r);
                if(rooms.size()<3)continue;
                shuffle(rooms.begin(),rooms.end(),rng);
                for(int a:rooms) {
                    int u=t,focus=-1;
                    for(int i:y.people[a]) {
                        int old=t?years[t-1].room[i]:previous[i];
                        if(y.locked[i] || (old==a && !y.unhappy[i]))continue;
                        if(focus<0 || y.wish[i]>y.wish[focus])focus=i;
                    }
                    if(focus<0)continue;
                    if(pass%3!=2)while(u+1<h && years[u+1].room[focus]==a && !years[u+1].locked[focus])++u;
                    vector<int> options=rooms;shuffle(options.begin(),options.end(),rng);
                    int d=y.dept[focus];auto rank=[&](int r){
                        int v=0;for(int i:y.people[r]){
                            int old=t?years[t-1].room[i]:previous[i];int after=u+1<h?years[u+1].room[i]:-1;
                            if(old!=r && after!=r)v+=2;
                            if(y.dept[i]==d)++v;
                        }return v;
                    };
                    if(pass%2==0)stable_sort(options.begin(),options.end(),[&](int x,int z){return rank(x)>rank(z);});
                    vector<int> chosen={a};
                    int old=t?years[t-1].room[focus]:previous[focus];
                    if(old>=0 && old!=a && floor[old]==floor[a] && y.beds[old])chosen.push_back(old);
                    for(int r:options)if(find(chosen.begin(),chosen.end(),r)==chosen.end()){
                        chosen.push_back(r);if(chosen.size()==3)break;
                    }
                    solve(t,u,chosen);
                }
            }
            cerr<<"roster pass="<<pass+1<<" regions="<<regions<<" accepted="<<accepted<<" delta="<<change<<"\n";
            if(before==change && pass>=2)break;
        }
        exportPlan(plan);
    }
};
