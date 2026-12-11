// Local search on a feasible multi-year plan. Each proposal stays inside one block,
// so block populations, department block counts and block preferences are invariant.
#include <cmath>

struct SearchYear {
    int year, budget, moves=0;
    vector<int> room, dept, beds, ready, readyTarget, offered, prevId, nextId;
    vector<char> locked, transfer, unhappy;
    vector<vector<int>> people, floorCount;
    vector<int> wish;
};
struct RepairJob {
    int first, last;
    vector<int> rooms;
    vector<int> occupancy;
};
struct RankingSearch {
    const Campus& c;
    mt19937 rng;
    vector<SearchYear> years;
    vector<vector<int>> previousPeople, blockRooms, peers, roomJobs;
    vector<int> previous, unhappyYears, suite, floor, nextDoor, prevDoor;
    vector<RepairJob> jobs;
    vector<pair<int,int>> active;
    int moveLimit, moveW, openW, repeatW, overloadW, readyW, floorW, repairW;
    int unhappyW, orderW, offerW, peerW;
    int change=0;
    RankingSearch(const Campus& campus,const Json& plan,int seed) : c(campus),rng(seed) {
        const Json& sc=c.input;
        const Json& w=sc.at("weights");
        moveLimit=sc.at("max_moves_per_resident");
        moveW=w.at("move"); openW=w.at("move_from_open_room"); repeatW=w.at("repeated_move");
        overloadW=w.at("move_overload"); readyW=w.at("ready_room_shortfall");
        floorW=w.at("extra_department_floor"); repairW=w.at("deferred_repair");
        unhappyW=w.at("repeat_dissatisfaction"); orderW=w.at("intake_order_break");
        offerW=w.at("changed_offer"); peerW=w.at("peer_distance");
        int n=c.students.size(), rooms=c.rooms.size(), blocks=c.blocks.size();
        previous=c.readRooms(sc.at("previous"));
        previousPeople.resize(rooms);
        for(int i=0;i<n;++i) if(previous[i]>=0) previousPeople[previous[i]].push_back(i);
        blockRooms.resize(blocks);
        for(int r=0;r<rooms;++r) blockRooms[c.rooms[r].block].push_back(r);
        floor.resize(rooms); suite.resize(rooms);
        int nf=0, ns=0;
        for(const auto& b : sc.at("buildings")) for(const auto& f : b.at("floors")) {
            for(const auto& s : f) {
                for(string id : s) { int r=c.roomId.at(id); floor[r]=nf; suite[r]=ns; }
                ++ns;
            }
            ++nf;
        }
        nextDoor.assign(rooms,-1); prevDoor.assign(rooms,-1);
        map<pair<int,int>,int> atDoor;
        for(int r=0;r<rooms;++r) atDoor[{floor[r],c.rooms[r].position}]=r;
        for(int r=0;r<rooms;++r) {
            auto it=atDoor.find({floor[r],c.rooms[r].position+1});
            if(it!=atDoor.end()) { nextDoor[r]=it->second; prevDoor[it->second]=r; }
        }
        peers.resize(n);
        for(const auto& link : sc.at("peer_links")) {
            int a=c.studentId.at(link[0].get<string>()), b=c.studentId.at(link[1].get<string>());
            peers[a].push_back(b); peers[b].push_back(a);
        }
        vector<string> departments;
        for(const auto& p : c.students) departments.push_back(p.department);
        map<string,int> deptId;
        for(const auto& y : sc.at("years")) {
            int t=years.size();
            SearchYear v;
            v.year=y.at("year"); v.budget=y.at("move_budget");
            v.room=c.readRooms(plan.at("years")[t].at("placements"));
            v.offered=c.readRooms(y.value("offered",Json::object()));
            v.transfer.resize(n); v.locked.resize(n); v.dept.resize(n); v.wish.resize(n); v.unhappy.resize(n);
            v.prevId.assign(n,-1); v.nextId.assign(n,-1);
            const auto& tr=y.at("transfers");
            for(auto it=tr.begin();it!=tr.end();++it) {
                int i=c.studentId.at(it.key()); departments[i]=it.value().get<string>(); v.transfer[i]=true;
            }
            const auto& fixed=y.at("fixed");
            for(auto it=fixed.begin();it!=fixed.end();++it) v.locked[c.studentId.at(it.key())]=true;
            for(const auto& g : y.value("roommate_groups",Json::array())) for(string id : g) v.locked[c.studentId.at(id)]=true;
            v.people.resize(rooms);
            map<pair<int,string>,int> last;
            for(int i=0;i<n;++i) {
                if(!deptId.count(departments[i])) { int d=deptId.size(); deptId[departments[i]]=d; }
                v.dept[i]=deptId[departments[i]];
                int r=v.room[i]; if(r<0) continue;
                v.people[r].push_back(i);
                int old=t?years.back().room[i]:previous[i];
                if(old>=0 && old!=r) ++v.moves;
                if(!v.locked[i]) active.push_back({t,i});
                if(c.students[i].first==v.year) {
                    auto key=make_pair(v.dept[i],c.students[i].gender);
                    if(last.count(key)) { v.prevId[i]=last[key]; v.nextId[last[key]]=i; }
                    last[key]=i;
                }
            }
            v.floorCount.assign(deptId.size(),vector<int>(nf));
            for(int i=0;i<n;++i) if(v.room[i]>=0) ++v.floorCount[v.dept[i]][floor[v.room[i]]];
            v.ready.resize(blocks);
            for(int r=0;r<rooms;++r) {
                int beds=y.at("beds").value(c.rooms[r].id,c.rooms[r].beds);
                v.beds.push_back(beds);
                if(beds>=3 && v.people[r].empty()) ++v.ready[c.rooms[r].block];
            }
            for(const auto& b : c.blocks) v.readyTarget.push_back(y.at("ready_room_target").at(b.id));
            years.push_back(v);
        }
        roomJobs.resize(rooms);
        for(const auto& job : sc.at("repair_windows")) {
            RepairJob j;
            j.first=job.at("first_year").get<int>()-years[0].year;
            j.last=job.at("last_year").get<int>()-years[0].year;
            j.occupancy.resize(years.size());
            for(string id : job.at("rooms")) {
                int r=c.roomId.at(id); j.rooms.push_back(r); roomJobs[r].push_back(jobs.size());
                for(int t=j.first;t<=j.last;++t) j.occupancy[t]+=years[t].people[r].size();
            }
            jobs.push_back(j);
        }
        unhappyYears.resize(n);
        for(int t=0;t<(int)years.size();++t) for(int i=0;i<n;++i) if(years[t].room[i]>=0)
            refreshWish(t,i);
        change=0;
    }
    int wishCost(int t,int i,bool* missed=nullptr) const {
        const SearchYear& v=years[t]; const Survey& a=c.survey[i];
        int r=v.room[i]; if(r<0) return 0;
        bool time=false, dark=false, quiet=false, study=false, company=false;
        for(int j : v.people[r]) if(j!=i) {
            const Survey& b=c.survey[j];
            bool later=a.hour>=0 && b.hour>a.hour;
            if(a.hour>=0 && b.hour>=0 && a.tolerance>=0 && abs(a.hour-b.hour)>a.tolerance) time=true;
            if(later && b.light) dark=true;
            if(b.noise || (later && b.sound)) quiet=true;
            if(b.hosts) study=true;
            if(a.companyType==1 && v.dept[i]==v.dept[j]) company=true;
            if(a.companyType==2 && v.dept[i]!=v.dept[j]) company=true;
        }
        int cost=time*a.bedtimeCost+(a.dark && dark)*a.darkCost+(a.quiet && quiet)*a.quietCost
                 +(a.privateStudy && study)*a.studyCost+(a.companyType && !company)*a.companyCost;
        int old=t?years[t-1].room[i]:previous[i];
        bool lost=false;
        if(a.keep && old>=0 && v.beds[old]==0) {
            const auto& mates=t?years[t-1].people[old]:previousPeople[old];
            bool activeMate=false, together=false;
            for(int j : mates) if(j!=i && v.room[j]>=0) {
                activeMate=true; if(v.room[j]==r) together=true;
            }
            lost=activeMate && !together;
            if(lost) cost+=a.keepCost;
        }
        if(missed) *missed=time || (a.dark && dark) || (a.quiet && quiet) || (a.privateStudy && study)
                           || (a.companyType && !company) || lost;
        return cost;
    }
    void refreshWish(int t,int i) {
        bool unhappy=false;
        int old=years[t].wish[i], now=wishCost(t,i,&unhappy);
        int k=unhappyYears[i], next=k+unhappy-years[t].unhappy[i];
        years[t].unhappy[i]=unhappy;
        if(old==now && k==next) return;
        change+=now-old+unhappyW*(max(0,next-1)-max(0,k-1));
        unhappyYears[i]=next; years[t].wish[i]=now;
    }
    int edge(int a,int b) const {
        if(a==b || (floor[a]==floor[b] && c.rooms[a].position+1==c.rooms[b].position)) return 0;
        return orderW;
    }
    int personEdges(const SearchYear& v,int i,int skip) const {
        int r=v.room[i], loss=(v.offered[i]>=0 && v.offered[i]!=r)*offerW;
        int a=v.prevId[i], b=v.nextId[i];
        if(a>=0 && a!=skip && edge(v.room[a],r))
            loss+=orderW;
        if(b>=0 && b!=skip && edge(r,v.room[b]))
            loss+=orderW;
        for(int j : peers[i]) if(j!=skip && v.room[j]>=0) {
            int s=v.room[j];
            if(c.rooms[s].block!=c.rooms[r].block) loss+=3*peerW;
            else if(floor[s]!=floor[r]) loss+=2*peerW;
            else if(suite[s]!=suite[r]) loss+=peerW;
        }
        return loss;
    }
    void occupancy(int t,int r,int delta,int before) {
        SearchYear& v=years[t]; int b=c.rooms[r].block;
        if(v.beds[r]>=3 && (before==0 || before+delta==0)) {
            int k=v.ready[b]; v.ready[b]+=(before+delta==0)?1:-1;
            change+=readyW*(max(0,v.readyTarget[b]-v.ready[b])-max(0,v.readyTarget[b]-k));
        }
        for(int index : roomJobs[r]) {
            RepairJob& job=jobs[index]; if(t<job.first || t>job.last) continue;
            auto first=job.occupancy.begin()+job.first, end=job.occupancy.begin()+job.last+1;
            bool old=*min_element(first,end)>0;
            job.occupancy[t]+=delta;
            change+=repairW*((*min_element(first,end)>0)-old);
        }
    }
    void changeFloor(SearchYear& v,int i,int a,int b) {
        if(floor[a]==floor[b]) return;
        auto& count=v.floorCount[v.dept[i]];
        if(--count[floor[a]]==0) change-=floorW;
        if(count[floor[b]]++==0) change+=floorW;
    }
    // Move i to b, or exchange i with j. Applying the inverse restores all caches.
    void edit(int t,int i,int j,int b) {
        SearchYear& v=years[t];
        int a=v.room[i];
        change-=personEdges(v,i,-1);
        if(j>=0) change-=personEdges(v,j,i);
        auto first=find(v.people[a].begin(),v.people[a].end(),i);
        if(j>=0) {
            auto second=find(v.people[b].begin(),v.people[b].end(),j);
            swap(*first,*second); v.room[j]=a; changeFloor(v,j,b,a);
        } else {
            occupancy(t,a,-1,v.people[a].size()); occupancy(t,b,1,v.people[b].size());
            *first=v.people[a].back(); v.people[a].pop_back(); v.people[b].push_back(i);
        }
        v.room[i]=b; changeFloor(v,i,a,b);
        change+=personEdges(v,i,-1);
        if(j>=0) change+=personEdges(v,j,i);
        for(int r : {a,b}) for(int k : v.people[r]) {
            refreshWish(t,k);
            if(t+1<(int)years.size() && c.survey[k].keep) refreshWish(t+1,k);
        }
    }
    // Evaluate the whole path first, including the move immediately after the edited interval.
    int pathDelta(int i,int first,int last,int dest,vector<int>& annual) const {
        int old=previous[i], proposed=old, count=0, nextCount=0, delta=0;
        for(int t=0;t<(int)years.size();++t) {
            const SearchYear& v=years[t];
            int r=v.room[i], s=t>=first && t<=last?dest:r;
            int was=old>=0 && r>=0 && old!=r;
            int now=proposed>=0 && s>=0 && proposed!=s;
            annual[t]+=now-was; count+=was; nextCount+=now;
            if(!v.transfer[i]) {
                if(was && v.beds[old]>0) delta-=openW;
                if(now && v.beds[proposed]>0) delta+=openW;
            }
            old=r; proposed=s;
        }
        if(nextCount>moveLimit) return 100000000;
        return delta+moveW*(nextCount-count)+repeatW*(nextCount*(nextCount-1)-count*(count-1))/2;
    }
    bool allowed(int t,int i,int j,int a,int b) const {
        const SearchYear& v=years[t];
        if(v.room[i]!=a || v.locked[i]) return false;
        if(j>=0) return v.room[j]==b && !v.locked[j];
        return (int)v.people[b].size()<v.beds[b];
    }
    int pick(int n) { return rng()%n; }
    struct Move { int i,j,a,b,first,last; };
    Move interval(int t,int i,int j,int b) {
        int a=years[t].room[i], first=t,last=t;
        while(first>0 && allowed(first-1,i,j,a,b)) --first;
        while(last+1<(int)years.size() && allowed(last+1,i,j,a,b)) ++last;
        return {i,j,a,b,first,last};
    }
    // Trial and rollback use the same state updates as a committed move.
    int evaluate(const Move& m,bool commit) {
        vector<int> annual(years.size());
        int delta=pathDelta(m.i,m.first,m.last,m.b,annual);
        if(m.j>=0) delta+=pathDelta(m.j,m.first,m.last,m.a,annual);
        if(delta>10000000) return delta;
        for(int k=0;k<(int)years.size();++k) {
            int excess=years[k].moves-years[k].budget;
            delta+=overloadW*(max(0,excess+annual[k])-max(0,excess));
        }
        int old=change;
        for(int k=m.first;k<=m.last;++k) edit(k,m.i,m.j,m.b);
        delta+=change-old;
        if(commit) {
            change=old+delta;
            for(int k=0;k<(int)years.size();++k) years[k].moves+=annual[k];
        } else {
            for(int k=m.last;k>=m.first;--k) edit(k,m.i,m.j,m.a);
        }
        return delta;
    }
    void exportPlan(Json& plan) const {
        for(int t=0;t<(int)years.size();++t) {
            auto& row=plan["years"][t]["placements"];
            for(int i=0;i<(int)c.students.size();++i)
                if(years[t].room[i]>=0) row[c.students[i].id]=c.rooms[years[t].room[i]].id;
        }
    }

    struct Option { int cost; Move move; };
    // A swap can span several autumns. Try the whole shared stay and the
    // two pieces ending or starting at t, so the residents can move at different dates.
    vector<Option> options(int t,int i,const vector<int>& targets) {
        const auto& y=years[t];
        vector<Option> result;
        int a=y.room[i];
        if(y.locked[i]) return result;
        for(int b:targets) {
            if(b==a || !y.beds[b] || (c.students[i].access && !c.rooms[b].access)) continue;
            auto partners=y.people[b];
            if((int)partners.size()<y.beds[b]) partners.push_back(-1);
            for(int j:partners) {
                if(j>=0 && (y.locked[j] || (c.students[j].access && !c.rooms[a].access))) continue;
                Move full=interval(t,i,j,b);
                auto test=[&](Move m) {
                    int cost=evaluate(m,false);
                    if(cost<10000000) result.push_back({cost,m});
                };
                test(full);
                if(full.first<t && t<full.last) {
                    Move left=full,right=full;
                    left.last=t;right.first=t;
                    test(left);test(right);
                }
            }
        }
        return result;
    }
    vector<int> targets(int t,int i) {
        const auto& y=years[t];
        int a=y.room[i],block=c.rooms[a].block;
        vector<int> rooms;
        auto add=[&](int b) {
            if(b>=0 && b!=a && c.rooms[b].block==block &&
               find(rooms.begin(),rooms.end(),b)==rooms.end()) rooms.push_back(b);
        };
        add(t?years[t-1].room[i]:previous[i]);
        if(t+1<(int)years.size()) add(years[t+1].room[i]);
        add(y.offered[i]);add(prevDoor[a]);add(nextDoor[a]);
        if(y.prevId[i]>=0) {int b=y.room[y.prevId[i]];add(b);add(nextDoor[b]);}
        if(y.nextId[i]>=0) {int b=y.room[y.nextId[i]];add(b);add(prevDoor[b]);}
        for(int j:peers[i]) add(y.room[j]);
        const auto& blockList=blockRooms[block];
        for(int k=0;k<8;++k) add(blockList[pick(blockList.size())]);
        return rooms;
    }
    void improve(int t,int i) {
        auto first=options(t,i,targets(t,i));
        if(first.empty()) return;
        shuffle(first.begin(),first.end(),rng);
        stable_sort(first.begin(),first.end(),
                    [](const Option& a,const Option& b){return a.cost<b.cost;});
        int best=0;
        vector<Move> path;
        set<int> triedRooms;
        for(const Option& opening:first) {
            Move m=opening.move;
            if(!triedRooms.insert(m.b).second) continue;
            int cost=opening.cost;
            if(cost<best) {best=cost;path={m};}
            // 第一步允许暂时增分。第二步只看室友、同伴和入住顺序相邻的人。
            evaluate(m,true);
            const auto& y=years[t];
            set<int> affected;
            for(int r:{m.a,m.b}) affected.insert(y.people[r].begin(),y.people[r].end());
            for(int moved:{m.i,m.j}) if(moved>=0) {
                affected.insert(y.prevId[moved]);affected.insert(y.nextId[moved]);
                affected.insert(peers[moved].begin(),peers[moved].end());
            }
            for(int j:affected) {
                if(j<0 || y.room[j]<0 || y.locked[j] || c.rooms[y.room[j]].block!=c.rooms[m.a].block) continue;
                auto rooms=targets(t,j);
                for(int r:{m.a,m.b}) if(find(rooms.begin(),rooms.end(),r)==rooms.end()) rooms.push_back(r);
                for(const Option& next:options(t,j,rooms)) {
                    if(cost+next.cost<best) {best=cost+next.cost;path={m,next.move};}
                }
            }
            swap(m.a,m.b);evaluate(m,true);
            if(triedRooms.size()==3) break;
        }
        for(const Move& m:path) evaluate(m,true);
    }
    void optimize(Json& plan) {
        for(int pass=0;pass<2;++pass) {
            int before=change;
            shuffle(active.begin(),active.end(),rng);
            for(auto entry:active) improve(entry.first,entry.second);
            cerr<<"Pass "<<pass+1<<", penalty change "<<change<<"\n";
            if(change==before) break;
        }
        exportPlan(plan);
    }
};
