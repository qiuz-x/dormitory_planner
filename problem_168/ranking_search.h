#pragma once
#include "../campus.h"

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
    vector<int> previous, unhappyYears, suite, floor;
    vector<RepairJob> jobs;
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
                activeMate=true;
                // A room trial can remove j from the roster before j has a new room.
                const auto& row=v.people[r];
                if(find(row.begin(),row.end(),j)!=row.end())together=true;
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
        if(--count[floor[a]]==0)
            change-=floorW;
        if(count[floor[b]]++==0)
            change+=floorW;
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
    int itineraryCost(int i,const vector<int>& path,vector<int>& counts) const {
        int old=previous[i], moves=0, loss=0;
        for(int t=0;t<(int)years.size();++t) {
            int r=path[t];
            if(old>=0 && r>=0 && old!=r) {
                ++moves; ++counts[t]; loss+=moveW;
                if(!years[t].transfer[i] && years[t].beds[old]>0) loss+=openW;
            }
            old=r;
        }
        return moves>moveLimit ? 100000000 : loss+repeatW*moves*(moves-1)/2;
    }
    vector<int> itinerary(int i) const {
        vector<int> path;
        for(const auto& y : years) path.push_back(y.room[i]);
        return path;
    }
    struct Step { int t,i,j,a,b; };
    // Commit a compound change only after scoring all residents' final itineraries.
    int trySteps(const vector<Step>& steps,bool keep=true,bool uphill=false) {
        if(steps.empty()) return 0;
        vector<int> ids;
        for(const auto& s : steps) {
            ids.push_back(s.i); if(s.j>=0) ids.push_back(s.j);
        }
        sort(ids.begin(),ids.end()); ids.erase(unique(ids.begin(),ids.end()),ids.end());
        vector<int> before(years.size()), after(years.size());
        int base=change;
        long long delta=0;
        for(int i : ids) delta-=itineraryCost(i,itinerary(i),before);
        for(const auto& s : steps) edit(s.t,s.i,s.j,s.b);
        for(int i : ids) delta+=itineraryCost(i,itinerary(i),after);
        for(int t=0;t<(int)years.size();++t) {
            int x=years[t].moves-years[t].budget;
            delta+=overloadW*(max(0,x+after[t]-before[t])-max(0,x));
        }
        int difference=(int)min(100000000LL,change+delta-base);
        if(keep && (difference<=0 || (uphill && difference<1000000))) {
            change+=delta;
            for(int t=0;t<(int)years.size();++t) years[t].moves+=after[t]-before[t];
            return difference;
        }
        for(auto it=steps.rbegin();it!=steps.rend();++it) edit(it->t,it->i,it->j,it->a);
        return difference;
    }

    long long variableLoss() const {
        long long loss=0;
        for(int i=0;i<(int)c.students.size();++i) {
            vector<int> counts(years.size());
            loss+=itineraryCost(i,itinerary(i),counts);
            loss+=unhappyW*max(0,unhappyYears[i]-1);
        }
        for(const auto& v : years) {
            loss+=overloadW*max(0,v.moves-v.budget);
            for(int b=0;b<(int)c.blocks.size();++b) loss+=readyW*max(0,v.readyTarget[b]-v.ready[b]);
            for(const auto& counts : v.floorCount) for(int n : counts) if(n) loss+=floorW;
            for(int i=0;i<(int)v.room.size();++i) if(v.room[i]>=0) {
                int r=v.room[i];
                loss+=v.wish[i];
                if(v.offered[i]>=0 && v.offered[i]!=r) loss+=offerW;
                if(v.nextId[i]>=0) loss+=edge(r,v.room[v.nextId[i]]);
                for(int j : peers[i]) if(j>i && v.room[j]>=0) {
                    int s=v.room[j];
                    if(c.rooms[s].block!=c.rooms[r].block) loss+=3*peerW;
                    else if(floor[s]!=floor[r]) loss+=2*peerW;
                    else if(suite[s]!=suite[r]) loss+=peerW;
                }
            }
        }
        for(const auto& job : jobs)
            if(*min_element(job.occupancy.begin()+job.first,job.occupancy.begin()+job.last+1)>0) loss+=repairW;
        return loss;
    }
    // Add the terms that are constant for within-block search but differ between
    // parents with different department-to-building assignments.
    long long totalLoss() const {
        long long full=variableLoss();
        const auto& w=c.input.at("weights");
        for(int t=0;t<(int)years.size();++t) {
            const auto& v=years[t]; const auto& y=c.input.at("years")[t];
            vector<int> empty(c.blocks.size()), extended(c.blocks.size()), population(c.blocks.size());
            vector<set<int>> departments(c.blocks.size());
            for(int r=0;r<(int)c.rooms.size();++r) empty[c.rooms[r].block]+=v.beds[r]-v.people[r].size();
            for(int i=0;i<(int)c.students.size();++i) {
                int r=v.room[i]; if(r<0) continue;
                int b=c.rooms[r].block;
                ++population[b]; departments[b].insert(v.dept[i]);
                if(v.year>=c.students[i].first+4) ++extended[b];
                const auto& requests=y.at("building_requests");
                const string& id=c.students[i].id;
                if(requests.contains(id)) {
                    const auto& req=requests.at(id); const auto& choices=req.at("blocks");
                    if(find(choices.begin(),choices.end(),c.blocks[b].id)==choices.end())
                        full+=w.at("unmet_request").get<int>()*req.at("priority").get<int>();
                }
                string department=c.students[i].department;
                for(int k=0;k<=t;++k) {
                    const auto& tr=c.input.at("years")[k].at("transfers");
                    if(tr.contains(id)) department=tr.at(id).get<string>();
                }
                const auto& pref=y.at("preferred_blocks"); const auto& gender=c.students[i].gender;
                if(pref.contains(department) && pref.at(department).contains(gender) &&
                   pref.at(department).at(gender)!=c.blocks[b].id) full+=w.at("outside_preferred").get<int>();
            }
            for(int b=0;b<(int)c.blocks.size();++b) {
                const string& id=c.blocks[b].id;
                full-=(int)departments[b].size()*floorW;
                full+=w.at("reserve_shortfall").get<int>()*max(0,y.at("reserve").at(id).get<int>()-empty[b]-extended[b]);
                full+=w.at("standby_shortfall").get<int>()*max(0,y.at("standby_beds").at(id).get<int>()-empty[b]);
                if(population[b] && c.input.at("buildings").at(id).at("temporary").get<bool>())
                    full+=w.at("temporary_block_year").get<int>();
            }
        }
        return full;
    }
    void exportPlan(Json& plan) const {
        for(int t=0;t<(int)years.size();++t) {
            auto& row=plan["years"][t]["placements"];
            for(int i=0;i<(int)c.students.size();++i)
                if(years[t].room[i]>=0) row[c.students[i].id]=c.rooms[years[t].room[i]].id;
        }
    }

    // Check the incremental cost against a fresh scoring of the whole plan.
    void finish(Json& plan, long long initial) const {
        exportPlan(plan);
        long long score = RankingSearch(c,plan,0).totalLoss();
        if(score != initial + change || score > initial)
            throw runtime_error("inconsistent optimization result");
        cerr << "penalty " << initial << " -> " << score << '\n';
    }
};
