// Build from the repository root with g++ -O3 -std=c++11 -I . problem_168/search/floor_flow/planner.cpp
#include "../room_pairs/campus.h"
#include "../../best/ranking_search.h"
#include <chrono>
#include <numeric>

// Rows are packets of stays, columns are room calendars. An empty packet
// represents spare beds. There is no bound on the number of rooms in a cycle.
const int INF = 10000000;
vector<int> assignment(const vector<vector<int>>& cost) {
    int n=cost.size();
    vector<int> u(n+1),v(n+1),owner(n+1),parent(n+1);
    for(int row=1;row<=n;++row) {
        owner[0]=row;
        vector<int> dist(n+1,INF);
        vector<bool> seen(n+1);
        int a=0;
        do {
            seen[a]=true;
            int i=owner[a],next=0,delta=INF;
            for(int b=1;b<=n;++b) if(!seen[b]) {
                int price=cost[i-1][b-1];
                if(price<INF && price-u[i]-v[b]<dist[b]) {
                    dist[b]=price-u[i]-v[b];parent[b]=a;
                }
                if(dist[b]<delta) {delta=dist[b];next=b;}
            }
            if(delta==INF)return {};
            for(int b=0;b<=n;++b) {
                if(seen[b]) {u[owner[b]]+=delta;v[b]-=delta;}
                else if(dist[b]<INF)dist[b]-=delta;
            }
            a=next;
        } while(owner[a]);
        while(a) {
            int b=parent[a];
            owner[a]=owner[b];a=b;
        }
    }
    vector<int> result(n);
    for(int b=1;b<=n;++b)result[owner[b]-1]=b-1;
    return result;
}

struct Flow : RankingSearch {
    using RankingSearch::RankingSearch;
    struct Stay {int id,room,start,end;};
    struct Packet {
        int room;
        vector<Stay> members;
        vector<int> size;
    };
    struct Cut {int t,block,dept,level,job;};
    vector<Packet> packets;
    vector<int> index,selected;
    int attempts=0,feasible=0,accepted=0,largest=0;
    long long arcs=0;

    Stay span(int t,int i) const {
        int r=years[t].room[i],l=t,h=t;
        while(l>0 && years[l-1].room[i]==r)--l;
        while(h+1<(int)years.size() && years[h+1].room[i]==r)++h;
        return {i,r,l,h};
    }
    bool freeToMove(Stay s) const {
        if(s.start==0 && previous[s.id]==s.room)return false;
        for(int t=s.start;t<=s.end;++t)if(years[t].locked[s.id])return false;
        return true;
    }
    bool forbidden(const Cut& cut,int i,int r) const {
        if(cut.job>=0) {
            const auto& rooms=jobs[cut.job].rooms;
            return find(rooms.begin(),rooms.end(),r)!=rooms.end();
        }
        return cut.dept>=0 && floor[r]==cut.level && years[cut.t].dept[i]==cut.dept;
    }

    // One packet per room, chosen from all stays crossing the pivot year.
    // Mandatory residents must leave the targeted floor or repair site.
    bool prepare(Cut cut,int pass) {
        const auto& y=years[cut.t];
        packets.clear();
        int mandatory=0;
        for(int r:blockRooms[cut.block]) {
            if(!y.beds[r])continue;
            vector<Stay> must,options;
            vector<int> ids=y.people[r];sort(ids.begin(),ids.end());
            for(int i:ids) {
                Stay s=span(cut.t,i);
                if(forbidden(cut,i,r)) {
                    if(!freeToMove(s))return false;
                    must.push_back(s);++mandatory;
                } else if(freeToMove(s))options.push_back(s);
            }
            Packet p;
            p.room=r;
            p.size.assign(years.size(),0);
            if(!must.empty())p.members=must;
            else if(!options.empty()) {
                shuffle(options.begin(),options.end(),rng);
                int kind=pass%4;
                if(kind==0 && cut.dept>=0)
                    stable_sort(options.begin(),options.end(),[&](Stay a,Stay b) {
                        return (y.dept[a.id]==cut.dept)<(y.dept[b.id]==cut.dept);
                    });
                Stay seed=options.front();
                for(Stay s:options) {
                    if(kind==0 && y.dept[s.id]!=y.dept[seed.id])continue;
                    if(kind==1 && s.id!=seed.id)continue;
                    if(kind==2 && (s.start!=seed.start || s.end!=seed.end))continue;
                    p.members.push_back(s);
                }
                if((int)y.people[r].size()<y.beds[r] && rng()%4==0)p.members.clear();
            }
            if(p.members.empty() && (int)y.people[r].size()==y.beds[r])continue;
            for(Stay s:p.members)for(int t=s.start;t<=s.end;++t)++p.size[t];
            packets.push_back(p);
        }
        if((cut.job>=0 || cut.dept>=0) && !mandatory)return false;
        return packets.size()>1;
    }

    int peerCost(int r,int q) const {
        return peerW*((floor[r]!=floor[q])+(suite[r]!=suite[q])+(c.rooms[r].block!=c.rooms[q].block));
    }

    // Score travel once per resident. Only changing rooms next to another
    // move changes the number of moves along a maximal stay.
    int travel(Stay s,int r) const {
        int i=s.id;
        int prev=s.start?years[s.start-1].room[i]:previous[i];
        int next=s.end+1<(int)years.size()?years[s.end+1].room[i]:-1;
        if(prev!=r && next<0)return 0;
        vector<int> before(years.size()),after(years.size());
        vector<int> path=itinerary(i);
        int cost=-itineraryCost(i,path,before);
        for(int k=s.start;k<=s.end;++k)path[k]=r;
        cost+=itineraryCost(i,path,after);
        for(int k=0;k<(int)years.size();++k) {
            int gap=years[k].moves-years[k].budget;
            cost+=overloadW*(max(0,gap+after[k]-before[k])-max(0,gap));
        }
        return cost;
    }

    // Marginal cost of replacing one packet in a room. The final scoring
    // pass resolves shared floor, neighbor, repair and survey costs exactly.
    int price(const Packet& in,const Packet& out,const Cut& cut) {
        int r=out.room,b=cut.block;
        if(in.room==r) {
            for(Stay s:in.members)if(forbidden(cut,s.id,r))return INF;
            return 0;
        }
        for(Stay s:in.members)
            if(forbidden(cut,s.id,r) || (c.students[s.id].access && !c.rooms[r].access))return INF;
        int cost=0;
        for(int t=0;t<(int)years.size();++t) {
            if(!in.size[t] && !out.size[t])continue;
            const auto& y=years[t];
            int before=y.people[r].size(),after=before+in.size[t]-out.size[t];
            if(after>y.beds[r])return INF;
            if((!before)!=(!after)) {
                if(y.beds[r]>=3) {
                    int gap=y.readyTarget[b]-y.ready[b];
                    cost+=readyW*(max(0,gap+int(!before)-int(!after))-max(0,gap));
                }
                for(int k:roomJobs[r]) {
                    auto& job=jobs[k];
                    if(t<job.first || t>job.last || k==cut.job)continue;
                    if(job.occupancy[t]!=before)continue;
                    bool other=false;
                    for(int j=job.first;j<=job.last;++j)if(j!=t && !job.occupancy[j])other=true;
                    if(!other)cost+=repairW*(int(!before)-int(!after));
                }
            }
        }
        ++arcs;
        for(Stay s:in.members) {
            int i=s.id;
            cost+=travel(s,r);
            for(int t=s.start;t<=s.end;++t) {
                const auto& y=years[t];
                if(y.offered[i]>=0)cost+=offerW*((y.offered[i]!=r)-(y.offered[i]!=s.room));
                int d=y.dept[i];
                if(floor[r]!=floor[s.room] && y.floorCount[d][floor[r]]==0)cost+=floorW;
                int a=y.prevId[i],z=y.nextId[i];
                if(a>=0 && selected[a]!=index[s.room])
                    cost+=edge(y.room[a],r)-edge(y.room[a],s.room);
                if(z>=0 && selected[z]!=index[s.room])
                    cost+=edge(r,y.room[z])-edge(s.room,y.room[z]);
                for(int q:peers[i]) if(y.room[q]>=0 && selected[q]!=index[s.room])
                    cost+=peerCost(r,y.room[q])-peerCost(s.room,y.room[q]);
            }
        }
        // Compare the new roster to the old roster at the destination.
        // Track repeat dissatisfaction across all years for each resident.
        vector<pair<int,int>> bad;
        auto update=[&](int i,int delta) {
            if(!delta)return;
            for(auto& q:bad)if(q.first==i) {q.second+=delta;return;}
            bad.push_back({i,delta});
        };
        for(int t=0;t<(int)years.size();++t) {
            if(!in.size[t] && !out.size[t])continue;
            auto& y=years[t];
            vector<int> old;
            old.swap(y.people[r]);
            for(int i:old)if(selected[i]!=index[r])y.people[r].push_back(i);
            for(auto s:in.members)if(s.start<=t && t<=s.end) {
                y.people[r].push_back(s.id);
                y.room[s.id]=r;
            }
            for(int i:y.people[r]) {
                bool missed=false;
                cost+=wishCost(t,i,&missed)-y.wish[i];
                update(i,int(missed)-int(y.unhappy[i]));
            }
            y.people[r].swap(old);
            for(auto s:in.members)if(s.start<=t && t<=s.end)y.room[s.id]=s.room;
        }
        for(auto q:bad) {
            int n=unhappyYears[q.first];
            cost+=unhappyW*(max(0,n+q.second-1)-max(0,n-1));
        }
        return cost;
    }

    // A floor exit may become profitable only after the displaced roommates
    // are resettled. Keep the exit in force until repair or rollback ends.
    bool allowed(Stay s,int r,Cut cut) const {
        if(s.start<=cut.t && cut.t<=s.end && forbidden(cut,s.id,r))return false;
        if(c.students[s.id].access && !c.rooms[r].access)return false;
        return true;
    }
    bool fits(Stay s,int r,Stay leaving) const {
        for(int t=s.start;t<=s.end;++t) {
            int seats=years[t].beds[r]-int(years[t].people[r].size());
            if(seats==0 && !(leaving.start<=t && t<=leaving.end))return false;
        }
        return true;
    }
    void append(vector<Step>& steps,Stay s,int to) {
        for(int k=s.start;k<=s.end;++k)steps.push_back({k,s.id,-1,s.room,to});
    }
    vector<Step> settle(Stay s,Cut cut) {
        vector<Step> moves,best;
        int bestCost=0;
        int a=s.room;
        Stay none={-1,-1,1,0};
        for(int b:blockRooms[cut.block]) {
            if(b==a || !allowed(s,b,cut))continue;
            if(!years[s.start].beds[b] || !years[s.end].beds[b])continue;
            if(floor[a]!=floor[b]) {
                int d=years[s.start].dept[s.id];
                if(!years[s.start].floorCount[d][floor[b]] && years[s.start].floorCount[d][floor[a]]>1)
                    continue;
            }
            moves.clear();append(moves,s,b);
            if(fits(s,b,none)) {
                int value=trySteps(moves,false);
                if(value<bestCost) {bestCost=value;best=moves;}
            }
            // Try each intersecting stay once. A trial can reorder the
            // occupancy vector, so take a snapshot before testing it.
            for(int t=s.start;t<=s.end;++t) {
                auto people=years[t].people[b];
                sort(people.begin(),people.end());
                for(int i:people) {
                    Stay other=span(t,i);
                    if(max(s.start,other.start)!=t || !freeToMove(other) || !allowed(other,a,cut))continue;
                    if(!fits(s,b,other) || !fits(other,a,s))continue;
                    moves.resize(s.end-s.start+1);append(moves,other,a);
                    int value=trySteps(moves,false);
                    if(value<bestCost) {bestCost=value;best=moves;}
                }
            }
        }
        return best;
    }
    void rollback(vector<Step>& history) {
        reverse(history.begin(),history.end());
        for(auto& s:history)swap(s.a,s.b);
        // Replay individual moves in reverse order. A resident can occur
        // multiple times in this journal. The full initial and final paths
        // determine the move-budget and repeat costs.
        trySteps(history,true,true);
    }
    int relaxed=0,restored=0;
    int improveCut(const vector<Step>& required,Cut cut,int delta) {
        int base=change;
        if(delta>=1000000)return delta;
        if(delta>int(required.size())*orderW+2*floorW && cut.job<0)return delta;
        ++relaxed;
        vector<Step> history=required;
        trySteps(required,true,true);
        for(int sweep=0;sweep<4;++sweep) {
            int old=change;
            vector<pair<int,int>> active;
            for(auto step:history) {
                const auto& y=years[step.t];
                for(int r:{step.a,step.b})for(int i:y.people[r]) {
                    active.push_back({i,step.t});
                    for(int j:{y.prevId[i],y.nextId[i]})if(j>=0)active.push_back({j,step.t});
                }
            }
            sort(active.begin(),active.end());
            active.erase(unique(active.begin(),active.end()),active.end());
            shuffle(active.begin(),active.end(),rng);
            set<pair<int,int>> visited;
            for(auto item:active) {
                int i=item.first,t=item.second;
                Stay s=span(t,i);
                if(!visited.insert({i,s.start}).second || !freeToMove(s))continue;
                if(c.rooms[s.room].block!=cut.block)continue;
                bool pressure=false;
                for(int k=s.start;k<=s.end;++k) {
                    auto& y=years[k];
                    if(personEdges(y,i,-1)>0 || y.floorCount[y.dept[i]][floor[s.room]]==1)pressure=true;
                    for(int q:y.people[s.room])if(y.wish[q])pressure=true;
                }
                if(!pressure)continue;
                auto steps=settle(s,cut);
                if(steps.empty())continue;
                trySteps(steps);
                history.insert(history.end(),steps.begin(),steps.end());
            }
            if(change==old)break;
        }
        int result=change-base;
        if(result>=0) {
            rollback(history);
            if(change!=base)throw runtime_error("Rollback error");
        } else if(delta>=0)++restored;
        return result;
    }

    int bestMiss=INF,lowerFloors=0;
    void solve(Cut cut,int pass) {
        if(!prepare(cut,pass))return;
        ++attempts;
        int n=packets.size();
        vector<vector<int>> costs(n,vector<int>(n));
        for(int k=0;k<n;++k) {
            index[packets[k].room]=k;
            for(auto s:packets[k].members)selected[s.id]=k;
        }
        int empty=-1;
        for(int a=0;a<n;++a) {
            if(packets[a].members.empty() && empty>=0) {
                costs[a]=costs[empty];continue;
            }
            if(packets[a].members.empty())empty=a;
            for(int b=0;b<n;++b) {
                costs[a][b]=price(packets[a],packets[b],cut);
                if(pass>0 && a!=b && costs[a][b]<INF && !packets[a].members.empty())
                    costs[a][b]+=int(rng()%(orderW+1))-orderW/2;
            }
        }
        for(auto& p:packets)for(auto s:p.members)selected[s.id]=-1;
        auto dest=assignment(costs);
        if(dest.empty())return;
        ++feasible;
        vector<int> seen(n);
        vector<Step> required;
        vector<vector<Step>> rest;
        for(int k=0;k<n;++k)if(!seen[k] && dest[k]!=k) {
            bool forced=false;
            vector<Step> steps;
            for(int a=k;!seen[a];a=dest[a]) {
                seen[a]=1;
                int r=packets[dest[a]].room;
                for(auto s:packets[a].members) {
                    if(forbidden(cut,s.id,s.room))forced=true;
                    for(int t=s.start;t<=s.end;++t)steps.push_back({t,s.id,-1,s.room,r});
                }
            }
            if(forced)required.insert(required.end(),steps.begin(),steps.end());
            else if(!steps.empty())rest.push_back(steps);
        }
        if(!required.empty()) {
            int delta=trySteps(required,false);
            int raw=delta;
            delta=improveCut(required,cut,delta);
            if(cut.job>=0 && pass<2)cerr<<"job "<<cut.job<<" t "<<cut.t<<" raw "<<raw<<" after "<<delta<<endl;
            bestMiss=min(bestMiss,delta);
            if(delta<0) {
                ++accepted;
                largest=max(largest,-delta);
                if(cut.dept>=0)++lowerFloors;
                cerr<<"cut "<<cut.t<<" block "<<cut.block<<" floor "<<cut.level<<" job "<<cut.job
                    <<" person-years "<<required.size()<<" raw "<<raw<<" delta "<<delta<<endl;
                return;
            }
        }
        for(auto& steps:rest) {
            int delta=trySteps(steps,false);
            if(delta<0) {trySteps(steps);++accepted;largest=max(largest,-delta);}
        }
    }
    vector<Cut> cuts(int mode,int limit) {
        vector<Cut> list;
        for(int t=0;t<(int)years.size();++t) {
            const auto& y=years[t];
            if(mode==0) {
                for(int k=0;k<(int)jobs.size();++k) {
                    const auto& job=jobs[k];
                    if(t<job.first || t>job.last)continue;
                    if(*min_element(job.occupancy.begin()+job.first,job.occupancy.begin()+job.last+1)>0)
                        list.push_back({t,c.rooms[job.rooms[0]].block,-1,-1,k});
                }
            }
            for(int b=0;b<(int)blockRooms.size();++b) {
                if(mode==2) {list.push_back({t,b,-1,-1,-1});continue;}
                if(mode!=1)continue;
                set<pair<int,int>> options;
                for(int r:blockRooms[b])for(int i:y.people[r])
                    options.insert({y.dept[i],floor[r]});
                for(auto item:options) {
                    int d=item.first,f=item.second;
                    if(y.floorCount[d][f]>limit)continue;
                    bool another=false;
                    for(auto key:options)if(key.first==d && key.second!=f)another=true;
                    if(another)list.push_back({t,b,d,f,-1});
                }
            }
        }
        shuffle(list.begin(),list.end(),rng);
        return list;
    }
    void run(int mode,int rounds,int limit) {
        auto start=chrono::steady_clock::now();
        index.assign(c.rooms.size(),-1);selected.assign(c.students.size(),-1);
        for(int pass=0;pass<rounds;++pass) {
            auto list=cuts(mode,limit);
            for(auto cut:list)solve(cut,pass);
            double secs=chrono::duration<double>(chrono::steady_clock::now()-start).count();
            cerr<<"pass "<<pass+1<<" cuts "<<attempts<<" matched "<<feasible<<" arcs "<<arcs
                <<" relaxed "<<relaxed<<" recovered "<<restored<<" bestCut "<<bestMiss<<" closed "<<lowerFloors<<" accepted "<<accepted
                <<" bestGain "<<largest<<" delta "<<change<<" seconds "<<secs<<endl;
        }
    }
};

int main(int argc,char** argv) {
    if(argc<8) {
        cerr<<"usage: flow input start output seed mode passes maxResidents"<<endl;
        return 1;
    }
    Json data,plan;
    ifstream(argv[1])>>data;ifstream(argv[2])>>plan;
    Campus campus(data);campus.readSurveys();
    Flow search(campus,plan,stoi(argv[4]));
    long long before=search.totalLoss();
    search.run(stoi(argv[5]),stoi(argv[6]),stoi(argv[7]));
    search.exportPlan(plan);
    RankingSearch rebuilt(campus,plan,0);
    long long score=rebuilt.totalLoss();
    cerr<<"initial "<<before<<" rebuilt "<<score<<" incremental "<<before+search.change<<endl;
    if(score>before || score!=before+search.change)return 2;
    ofstream out(argv[3]);out<<plan.dump()<<'\n';
    return out?0:3;
}
