#include "../room_pairs/campus.h"
#include <tuple>
#include "ranking_search.h"

struct ReturnSearch : RankingSearch {
    using RankingSearch::RankingSearch;
    struct Shift {int person, from, to, first, last;};
    struct State {int rank, loss; vector<Shift> shifts;};
    int tested=0, saved=0, best=0;
    vector<Shift> winner;

    // The room may be temporarily over capacity while the chain is open.
    // All other scoring terms, including moves after the interval, stay exact.
    bool shift(Shift s,bool undo=false) {
        if(undo) swap(s.from,s.to);
        auto path=itinerary(s.person);
        vector<int> before(years.size()),after(years.size());
        int old=itineraryCost(s.person,path,before);
        for(int t=s.first;t<=s.last;++t) path[t]=s.to;
        int fee=itineraryCost(s.person,path,after);
        if(fee>=100000000) return false;
        change+=fee-old;
        for(int t=s.first;t<=s.last;++t) edit(t,s.person,-1,s.to);
        for(int t=s.first;t<=min(s.last+1,(int)years.size()-1);++t) {
            auto& y=years[t];int excess=y.moves-y.budget;
            y.moves+=after[t]-before[t];
            change+=overloadW*(max(0,y.moves-y.budget)-max(0,excess));
        }
        return true;
    }
    void replay(const vector<Shift>& path,bool undo=false) {
        if(undo) for(auto it=path.rbegin();it!=path.rend();++it) shift(*it,true);
        else for(auto s:path) shift(s);
    }
    Shift stay(int t,int i,int dest) const {
        int a=years[t].room[i],l=t,u=t;
        while(l && years[l-1].room[i]==a && !years[l-1].locked[i] && years[l-1].beds[dest]) --l;
        while(u+1<(int)years.size() && years[u+1].room[i]==a && !years[u+1].locked[i] && years[u+1].beds[dest]) ++u;
        return {i,a,dest,l,u};
    }
    pair<int,int> conflict(const vector<Shift>& path) const {
        for(auto s:path) for(int t=s.first;t<=s.last;++t)
            if((int)years[t].people[s.to].size()>years[t].beds[s.to]) return {t,s.to};
        return {-1,-1};
    }
    void remember(const vector<Shift>& path) {
        if(change<best) {best=change;winner=path;}
    }

    void search(int t,int i,int home,int width,int depth) {
        if(years[t].locked[i] || (c.students[i].access && !c.rooms[home].access)) return;
        int baseline=change;best=baseline;winner.clear();
        Shift root=stay(t,i,home);root.first=t;
        vector<State> beam;
        for(int end=root.last;end>=t;--end) {
            Shift s=root;s.last=end;
            if(!shift(s)) continue;
            vector<Shift> steps={s};if(conflict(steps).first<0) remember(steps);
            beam.push_back({change,change,steps});shift(s,true);
        }
        for(int layer=1;layer<depth && !beam.empty();++layer) {
            vector<State> next;
            for(const State& parent:beam) {
                replay(parent.shifts);
                auto full=conflict(parent.shifts);set<int> used;set<pair<int,int>> moves;
                for(auto s:parent.shifts) used.insert(s.person);
                if(full.first>=0) {
                    for(int j:years[full.first].people[full.second]) moves.insert({full.first,j});
                } else {
                    // Even with a spare bed, the return can disturb a roommate.
                    // Search the residents on both sides of the most recent shift.
                    const Shift& s=parent.shifts.back();
                    for(int k=s.first;k<=s.last;++k) for(int r:{s.from,s.to})
                        for(int j:years[k].people[r]) moves.insert({k,j});
                }
                set<tuple<int,int,int,int>> distinct;
                for(auto m:moves) {
                    int k=m.first,j=m.second;
                    if(used.count(j) || years[k].locked[j]) continue;
                    int a=years[k].room[j];
                    for(int b:blockRooms[c.rooms[a].block]) {
                        if(b==a || !years[k].beds[b] || (c.students[j].access && !c.rooms[b].access)) continue;
                        Shift s=stay(k,j,b);
                        if(!distinct.insert(make_tuple(j,b,s.first,s.last)).second) continue;
                        int debt=0;
                        for(int v=s.first;v<=s.last;++v) debt+=years[v].people[b].size()>=(size_t)years[v].beds[b];
                        if(layer+1==depth && debt) continue;
                        if(!shift(s)) continue;
                        vector<Shift> path=parent.shifts;path.push_back(s);
                        auto left=conflict(path);bool valid=left.first<0;
                        if(valid) remember(path);
                        // A compensating move can itself be profitable even if the
                        // original resident ultimately keeps the incumbent room.
                        if(valid && path.size()>1) {
                            const Shift original=path.front();shift(original,true);
                            vector<Shift> suffix(path.begin()+1,path.end());
                            if(conflict(suffix).first<0 && (int)years[original.first].people[original.from].size()<=years[original.first].beds[original.from]) {
                                bool fits=true;
                                for(int v=original.first;v<=original.last;++v)
                                    fits &= (int)years[v].people[original.from].size()<=years[v].beds[original.from];
                                if(fits) remember(suffix);
                            }
                            shift(original);
                        }
                        if(layer+1<depth) {
                            int rank=change+(valid?0:moveW+overloadW*debt);
                            if((int)next.size()<width*3 || rank<next.back().rank) {
                                State candidate={rank,change,path};
                                auto pos=upper_bound(next.begin(),next.end(),rank,[](int x,const State& y){return x<y.rank;});
                                next.insert(pos,candidate);
                                if((int)next.size()>width*3) next.pop_back();
                            }
                        }
                        shift(s,true);
                    }
                }
                replay(parent.shifts,true);
            }
            // Avoid using the entire beam on the same assignment reached in a
            // different order. Distinct residents move at most once in a chain.
            set<vector<tuple<int,int,int,int>>> seen;beam.clear();
            for(auto& state:next) {
                vector<tuple<int,int,int,int>> key;
                for(auto s:state.shifts) key.emplace_back(s.person,s.to,s.first,s.last);
                sort(key.begin(),key.end());if(!seen.insert(key).second)continue;
                beam.push_back(state);if((int)beam.size()>=width)break;
            }
        }
        if(change!=baseline) throw runtime_error("Chain rollback mismatch");
        if(!winner.empty()){replay(winner);++saved;}
        ++tested;
    }
    void run(int width,int depth,int limit) {
        vector<pair<int,int>> roots;
        for(int t=0;t<(int)years.size();++t) for(int i=0;i<(int)c.students.size();++i) {
            int a=years[t].room[i],b=t?years[t-1].room[i]:previous[i];
            if(a>=0 && b>=0 && a!=b && !years[t].transfer[i] && years[t].beds[b] && c.rooms[a].block==c.rooms[b].block)
                roots.push_back({t,i});
        }
        shuffle(roots.begin(),roots.end(),rng);
        for(auto e:roots) {
            int t=e.first,i=e.second,a=years[t].room[i],b=t?years[t-1].room[i]:previous[i];
            if(a!=b && b>=0 && years[t].beds[b] && c.rooms[a].block==c.rooms[b].block) search(t,i,b,width,depth);
            if(tested==limit) break;
        }
        cerr<<"roots="<<tested<<" accepted="<<saved<<" delta="<<change<<"\n";
    }
};

// Refine the two ends of a site transfer. Each changed resident can choose
// any door in the new building. Residents left behind can use the beds freed
// by the transfer. Price the full path, including the year just after a swap.
struct SitePolish : RankingSearch {
    using RankingSearch::RankingSearch;
    void place(int t,int i,const vector<int>& doors) {
        const auto& y=years[t];int a=y.room[i];
        if(y.locked[i])return;
        vector<Step> best;int low=0;
        for(int b:doors) {
            if(b==a || !y.beds[b] || (c.students[i].access && !c.rooms[b].access))continue;
            auto partners=y.people[b];partners.push_back(-1);
            for(int j:partners) {
                if(j>=0 && (y.locked[j] || (c.students[j].access && !c.rooms[a].access)))continue;
                // The second resident can graduate earlier. In that case the
                // first resident may still occupy their bed in later years.
                auto step=[&](int k,Step& s) {
                    const auto& v=years[k];if(v.room[i]!=a || v.locked[i])return false;
                    int mate=j>=0 && v.room[j]==b?j:-1;
                    if(mate>=0 && v.locked[mate])return false;
                    if(mate<0 && (int)v.people[b].size()>=v.beds[b])return false;
                    s={k,i,mate,a,b};return true;
                };
                int l=t,u=t;Step entry;if(!step(t,entry))continue;
                while(l && step(l-1,entry))--l;
                while(u+1<(int)years.size() && step(u+1,entry))++u;
                for(int start=l;start<=t;++start) {
                    vector<Step> trial;
                    for(int end=start;end<=u;++end) {
                        step(end,entry);trial.push_back(entry);if(end<t)continue;
                        int delta=trySteps(trial,false);if(delta<low){low=delta;best=trial;}
                    }
                }
            }
        }
        if(low<0)trySteps(best);
    }
    void run(const Json& initial,Json& plan,int passes) {
        int h=years.size();
        vector<set<int>> near(h),vacated(h);
        for(int t=0;t<h;++t) {
            auto old=c.readRooms(initial.at("years")[t].at("placements"));const auto& y=years[t];
            for(int i=0;i<(int)old.size();++i)if(old[i]!=y.room[i]) {
                near[t].insert(i);vacated[t].insert(old[i]);
                for(int r:{old[i],y.room[i]})for(int j:y.people[r])near[t].insert(j);
            }
            auto more=near[t];
            for(int i:more) {
                for(int j:{y.prevId[i],y.nextId[i]})if(j>=0)near[t].insert(j);
                for(int j:peers[i])if(y.room[j]>=0)near[t].insert(j);
            }
        }
        for(int pass=0;pass<passes;++pass) {
            int old=change;
            for(int t=0;t<h;++t) {
                vector<int> ids(near[t].begin(),near[t].end());shuffle(ids.begin(),ids.end(),rng);
                for(int i:ids)place(t,i,blockRooms[c.rooms[years[t].room[i]].block]);
                map<int,vector<int>> released;
                for(int r:vacated[t])released[c.rooms[r].block].push_back(r);
                for(auto& block:released) {
                    for(int a:blockRooms[block.first]) {
                        auto people=years[t].people[a];
                        for(int i:people)place(t,i,block.second);
                    }
                }
            }
            if(change==old)break;
        }
        exportPlan(plan);
    }
};
void explainMoves(const Campus& c,const Json& plan) {
    RankingSearch s(c,plan,0);int inherited=0,total=0;
    for(int t=0;t<(int)s.years.size();++t) {
        const auto& y=s.years[t];int local=0,cross=0;
        for(int i=0;i<(int)c.students.size();++i) {
            int a=t?s.years[t-1].room[i]:s.previous[i],b=y.room[i];
            if(a<0 || b<0 || a==b || y.transfer[i] || !y.beds[a])continue;
            if(c.rooms[a].block==c.rooms[b].block)++local;else ++cross;
            bool retained=s.previous[i]==a;
            for(int k=0;k<t;++k)retained &= s.years[k].room[i]==a;
            inherited+=retained;
        }
        total+=local+cross;cerr<<y.year<<" same building="<<local<<" different building="<<cross<<"\n";
    }
    const auto& y=s.years.front();const auto& data=c.input.at("years")[0];
    map<int,set<string>> genders;
    map<pair<int,string>,map<int,int>> weights;
    map<pair<int,string>,int> pin;
    for(int i=0;i<(int)c.students.size();++i)if(y.room[i]>=0) {
        int d=y.dept[i];string g=c.students[i].gender,dep=c.students[i].department;
        if(data.at("transfers").contains(c.students[i].id))dep=data.at("transfers").at(c.students[i].id).get<string>();
        genders[d].insert(g);
        auto key=make_pair(d,g);const auto& pins=data.at("pinned_blocks");
        if(pins.contains(dep) && pins.at(dep).contains(g))pin[key]=c.blockId.at(pins.at(dep).at(g));
        if(data.at("fixed").contains(c.students[i].id))pin[key]=c.rooms[y.room[i]].block;
        int a=s.previous[i];if(a>=0 && !y.transfer[i] && y.beds[a])++weights[key][c.rooms[a].block];
    }
    int bound=0;
    for(const auto& entry:weights) {
        auto key=entry.first;
        if((int)genders[key.first].size()!=c.input.at("max_department_buildings").get<int>())continue;
        int sum=0,keep=0;
        for(auto w:entry.second) {
            sum+=w.second;
            if(c.blocks[w.first].gender==key.second && (!pin.count(key) || pin[key]==w.first))keep=max(keep,w.second);
        }
        bound+=sum-keep;
    }
    cerr<<"Inherited room="<<inherited<<"/"<<total<<" first-year cross-building lower bound="<<bound<<"\n";
}
int main(int argc,char** argv) {
    if(argc==4 && string(argv[3])=="report") {
        Json data,plan;ifstream input(argv[1]),checkpoint(argv[2]);input>>data;checkpoint>>plan;
        Campus c(data);c.readSurveys();explainMoves(c,plan);return 0;
    }
    if(argc==6 && string(argv[4])=="rosters") {
        Json data,plan;ifstream in(argv[1]),base(argv[2]);in>>data;base>>plan;
        Campus c(data);c.readSurveys();RosterSearch s(c,plan,42);long long initial=s.totalLoss();s.run(plan,stoi(argv[5]));
        RankingSearch check(c,plan,0);if(check.totalLoss()!=initial+s.change)throw runtime_error("Roster score mismatch");
        ofstream out(argv[3]);out<<plan.dump();cerr<<"rosters loss="<<initial+s.change<<"\n";return out?0:1;
    }
    if(argc==7 && string(argv[4])=="polish") {
        Json data,plan,base;ifstream in(argv[1]),candidate(argv[2]),prior(argv[5]);in>>data;candidate>>plan;prior>>base;
        Campus c(data);c.readSurveys();SitePolish s(c,plan,42);long long initial=s.totalLoss();s.run(base,plan,stoi(argv[6]));
        RankingSearch check(c,plan,0);if(check.totalLoss()!=initial+s.change)throw runtime_error("Polish score mismatch");
        ofstream out(argv[3]);out<<plan.dump();cerr<<"polished "<<initial<<" -> "<<initial+s.change<<"\n";return out?0:1;
    }
    if(argc==5 && string(argv[4])=="sites") {
        Json data,plan;ifstream in(argv[1]),base(argv[2]);in>>data;base>>plan;
        Campus campus(data);campus.readSurveys();ArrivalSearch search(campus,plan,0);
        search.run(plan,argv[3]);ofstream out(argv[3]);out<<plan.dump();return out?0:1;
    }
    if(argc!=8) {cerr<<"planner input start output seed width depth roots\n";return 1;}
    Json sc,plan;ifstream input(argv[1]),base(argv[2]);input>>sc;base>>plan;
    Campus c(sc);c.readSurveys();ReturnSearch search(c,plan,stoi(argv[4]));
    long long initial=search.totalLoss();search.run(stoi(argv[5]),stoi(argv[6]),stoi(argv[7]));
    search.exportPlan(plan);RankingSearch verify(c,plan,0);
    if(initial+search.change!=verify.totalLoss())throw runtime_error("Score mismatch");
    ofstream out(argv[3]);out<<plan.dump();cerr<<"loss="<<initial+search.change<<"\n";return out?0:1;
}
