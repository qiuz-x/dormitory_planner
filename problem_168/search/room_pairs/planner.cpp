#include "campus.h"
#include "ranking_search.h"
#include <chrono>
#include <functional>

struct Region {
    int block, floor1, floor2, first, pressure;
};

struct PairSearch : RankingSearch {
    using RankingSearch::RankingSearch;
    using Choice = vector<Step>;

    vector<Region> regions() const {
        vector<Region> result;
        for (int b=0; b<(int)blockRooms.size(); ++b) {
            set<int> levels;
            for (int r : blockRooms[b]) levels.insert(floor[r]);
            for (auto level=levels.begin(); level!=levels.end(); ++level) {
                auto second=next(level);
                if (second==levels.end()) break;
                for (int t=0; t+1<(int)years.size(); ++t) {
                    int pressure=0;
                    for (int k=t; k<=t+1; ++k) for (int r : blockRooms[b]) {
                        if (floor[r]!=*level && floor[r]!=*second) continue;
                        const SearchYear& y=years[k];
                        for (int i : y.people[r]) if (!y.locked[i]) {
                            int old=k?years[k-1].room[i]:previous[i];
                            if (old>=0 && y.beds[old]) continue;
                            pressure+=y.wish[i]+(y.unhappy[i] && unhappyYears[i]>1)*unhappyW;
                            if (y.nextId[i]>=0) pressure+=edge(r,y.room[y.nextId[i]]);
                        }
                    }
                    result.push_back({b,*level,*second,t,pressure});
                }
            }
        }
        stable_sort(result.begin(),result.end(),[](Region a,Region b){return a.pressure>b.pressure;});
        return result;
    }

    // Keep up to 'limit' movable residents per year. Each subset then gives
    // exactly one partition between the two rooms, including vacancies.
    vector<Choice> partitions(int t,int a,int b,int limit) {
        const SearchYear& y=years[t];
        vector<pair<int,int>> movable;
        for (int r : {a,b}) for (int i : y.people[r]) {
            int dest=r==a?b:a;
            if (y.locked[i] || !y.beds[dest] || (c.students[i].access && !c.rooms[dest].access)) continue;
            int old=t?years[t-1].room[i]:previous[i];
            int future=t+1<(int)years.size()?years[t+1].room[i]:-1;
            int anchors=(old==r)+(future==r);
            movable.push_back({anchors,i});
        }
        shuffle(movable.begin(),movable.end(),rng);
        stable_sort(movable.begin(),movable.end(),[](pair<int,int> a,pair<int,int> b){return a.first<b.first;});
        if ((int)movable.size()>limit) movable.resize(limit);
        vector<Choice> result;
        for (int mask=0; mask<(1<<(int)movable.size()); ++mask) {
            vector<int> left,right;
            for (int k=0; k<(int)movable.size(); ++k) if (mask&(1<<k)) {
                int i=movable[k].second;
                (y.room[i]==a?left:right).push_back(i);
            }
            int balance=(int)left.size()-(int)right.size();
            if ((int)y.people[a].size()-balance>y.beds[a] || (int)y.people[b].size()+balance>y.beds[b]) continue;
            Choice steps;
            int common=min(left.size(),right.size());
            for (int k=0;k<common;++k) steps.push_back({t,left[k],right[k],a,b});
            for (int k=common;k<(int)left.size();++k) steps.push_back({t,left[k],-1,a,b});
            for (int k=common;k<(int)right.size();++k) steps.push_back({t,right[k],-1,b,a});
            result.push_back(steps);
        }
        return result;
    }

    struct PathPrice { int loss; vector<int> counts; };
    // For a given student there are just four paths: change neither year,
    // the first, the second, or both. Price all four before the nested loop.
    int solvePair(int t,int a,int b,int limit,long long& tried) {
        auto first=partitions(t,a,b,limit), second=partitions(t+1,a,b,limit);
        if (first.size()*second.size()==1) return 0;
        vector<int> ids;
        for (int k=t;k<=t+1;++k) for (int r:{a,b})
            ids.insert(ids.end(),years[k].people[r].begin(),years[k].people[r].end());
        sort(ids.begin(),ids.end()); ids.erase(unique(ids.begin(),ids.end()),ids.end());
        vector<vector<PathPrice>> price(ids.size(),vector<PathPrice>(4));
        for (int j=0;j<(int)ids.size();++j) for (int bits=0;bits<4;++bits) {
            int i=ids[j];auto path=itinerary(i);
            for(int k=0;k<2;++k) if(bits&(1<<k)) path[t+k]=path[t+k]==a?b:a;
            auto& p=price[j][bits];p.counts.resize(years.size());
            p.loss=itineraryCost(i,path,p.counts);
        }
        // Nothing outside these students, their active next-year roommates
        // affected by a closure, the two rooms and incident edges can improve.
        int allowance=0;
        for(int k=t;k<=t+1;++k) {
            const auto& y=years[k];set<int> depts;
            for(int r:{a,b}) {
                if(y.beds[r]>=3) allowance+=readyW;
                for(int job:roomJobs[r]) if(k>=jobs[job].first && k<=jobs[job].last) allowance+=repairW;
                for(int i:y.people[r]) {
                    allowance+=y.wish[i]+(y.unhappy[i] && unhappyYears[i]>1)*unhappyW+personEdges(y,i,-1);
                    depts.insert(y.dept[i]);
                    if(k+1<(int)years.size() && years[k+1].room[i]>=0 && c.survey[i].keep && !years[k+1].beds[r])
                        allowance+=c.survey[i].keepCost+unhappyW;
                }
            }
            if(floor[a]!=floor[b]) for(int d:depts) for(int r:{a,b}) {
                int local=0;for(int i:y.people[r]) local+=y.dept[i]==d;
                if(local && local==y.floorCount[d][floor[r]]) allowance+=floorW;
            }
        }
        auto masks=[&](const vector<Choice>& choices) {
            vector<unsigned long long> out;
            for(const Choice& s:choices) {
                unsigned long long m=0;
                for(const Step& e:s) for(int i:{e.i,e.j}) if(i>=0)
                    m|=1ULL<<(lower_bound(ids.begin(),ids.end(),i)-ids.begin());
                out.push_back(m);
            }
            return out;
        };
        auto m1=masks(first),m2=masks(second);
        int best=0; Choice winning;
        for(size_t x=0;x<first.size();++x) for(size_t z=0;z<second.size();++z) {
            unsigned long long changed=m1[x]|m2[z];
            if(!changed) continue;
            ++tried;
            int loss=0,counts[3]={};
            for(auto bits=changed;bits;bits&=bits-1) {
                int j=__builtin_ctzll(bits);
                int code=((m1[x]>>j)&1)+2*((m2[z]>>j)&1);
                const auto& p=price[j][code];const auto& base=price[j][0];
                loss+=p.loss-base.loss;
                for(int k=0;k<3 && t+k<(int)years.size();++k) counts[k]+=p.counts[t+k]-base.counts[t+k];
            }
            for(int k=0;k<3 && t+k<(int)years.size();++k) {
                int excess=years[t+k].moves-years[t+k].budget;
                loss+=overloadW*(max(0,excess+counts[k])-max(0,excess));
            }
            if(loss-allowance>=best) continue;
            Choice trial=first[x];trial.insert(trial.end(),second[z].begin(),second[z].end());
            int delta=trySteps(trial,false);
            if(delta<best){best=delta;winning=trial;}
        }
        if(best<0) trySteps(winning);
        return best;
    }

    // A resident keeps or exchanges their two room labels throughout the window.
    // Roommate requirements join the affected residents into one binary decision.
    // Bed capacity is checked independently in every year.
    struct Bundle {
        Choice steps;
        vector<int> balance, moves;
        int cost=0;
        bool blocked=false;
    };
    struct Partners {
        vector<int> parent;
        explicit Partners(int size):parent(size) {
            for(int i=0;i<size;++i) parent[i]=i;
        }
        int root(int i){return parent[i]==i?i:parent[i]=root(parent[i]);}
        void join(int a,int b){parent[root(a)]=root(b);}
    };

    int bundlePair(int a,int b,int first,int last,int target) {
        int h=years.size();
        vector<int> ids;
        for(int t=first;t<=last;++t) for(int r:{a,b}) {
            const auto& rr=years[t].people[r];ids.insert(ids.end(),rr.begin(),rr.end());
        }
        sort(ids.begin(),ids.end());ids.erase(unique(ids.begin(),ids.end()),ids.end());
        auto index=[&](int i){return int(lower_bound(ids.begin(),ids.end(),i)-ids.begin());};
        Partners connected(ids.size());
        for(int t=first;t<=last;++t) for(const auto& team:teams[t]) {
            int r=years[t].room[team.front()];
            if(r==a || r==b) for(int i:team) connected.join(index(team.front()),index(i));
        }
        vector<Bundle> all(ids.size());
        int required=connected.root(index(target));
        for(int j=0;j<(int)ids.size();++j) {
            int i=ids[j];auto path=itinerary(i);
            Bundle& item=all[connected.root(j)];
            if(item.balance.empty()){item.balance.resize(h);item.moves.resize(h);}
            vector<int> was(h),now(h);
            int oldFee=itineraryCost(i,path,was);
            for(int t=first;t<=last;++t) {
                int r=path[t];if(r!=a && r!=b) continue;
                int dest=r==a?b:a;
                if(pinned[t].count(i) || !years[t].beds[dest] || (c.students[i].access && !c.rooms[dest].access))
                    item.blocked=true;
                path[t]=dest;item.steps.push_back({t,i,-1,r,dest});
                item.balance[t]+=(dest==a?1:-1);
            }
            int newFee=itineraryCost(i,path,now);
            if(newFee>=100000000) item.blocked=true;
            else item.cost+=newFee-oldFee;
            for(int t=0;t<h;++t)item.moves[t]+=now[t]-was[t];
        }
        if(all[required].blocked) return 0;
        vector<Bundle> items;
        for(int j=0;j<(int)all.size();++j) if(j!=required && !all[j].blocked && !all[j].steps.empty())
            items.push_back(all[j]);
        // Branch first on stays affecting the most years. Rare large rooms can
        // still use the same search by keeping a smaller set of optional stays.
        shuffle(items.begin(),items.end(),rng);
        stable_sort(items.begin(),items.end(),[](const Bundle& x,const Bundle& y){return x.steps.size()>y.steps.size();});
        if(items.size()>16) items.resize(16);
        int n=items.size();
        vector<vector<int>> neg(n+1,vector<int>(h)),pos=neg;
        for(int k=n-1;k>=0;--k) for(int t=first;t<=last;++t) {
            neg[k][t]=neg[k+1][t]+min(0,items[k].balance[t]);
            pos[k][t]=pos[k+1][t]+max(0,items[k].balance[t]);
        }
        vector<int> lo(h),hi(h);
        for(int t=first;t<=last;++t) {
            lo[t]=(int)years[t].people[b].size()-years[t].beds[b];
            hi[t]=years[t].beds[a]-(int)years[t].people[a].size();
        }
        // Drop branches whose movement charges alone exceed all the local
        // penalties that could disappear from the incumbent.
        int allowance=0;
        for(int t=first;t<=last;++t) for(int r:{a,b}) {
            const auto& y=years[t];set<int> dept;
            if(y.beds[r]>=3 && y.ready[c.rooms[r].block]<y.readyTarget[c.rooms[r].block]) allowance+=readyW;
            for(int job:roomJobs[r]) if(t>=jobs[job].first && t<=jobs[job].last) allowance+=repairW;
            for(int i:y.people[r]) {
                allowance+=y.wish[i]+(y.unhappy[i] && unhappyYears[i]>1)*unhappyW+personEdges(y,i,-1);
                if(floor[a]!=floor[b]) dept.insert(y.dept[i]);
                if(t+1<h && years[t+1].room[i]>=0 && c.survey[i].keep && !years[t+1].beds[r])
                    allowance+=c.survey[i].keepCost+unhappyW;
            }
            for(int d:dept) {
                int local=0;for(int i:y.people[r]) local+=y.dept[i]==d;
                if(local==y.floorCount[d][floor[r]]) allowance+=floorW;
            }
        }
        vector<int> saved(n+1);
        for(int k=n-1;k>=0;--k)saved[k]=saved[k+1]+min(0,items[k].cost);
        vector<vector<int>> moveSavings(n+1,vector<int>(h));
        for(int k=n-1;k>=0;--k) for(int t=first;t<=min(h-1,last+1);++t)
            moveSavings[k][t]=moveSavings[k+1][t]+min(0,items[k].moves[t]);
        Choice trial=all[required].steps,winning;
        vector<int> balance=all[required].balance,annual=all[required].moves;
        int best=0;
        function<void(int,int)> visit=[&](int k,int moveCost) {
            int optimistic=moveCost+saved[k]-allowance;
            for(int t=first;t<=min(h-1,last+1);++t) {
                int excess=years[t].moves-years[t].budget;
                optimistic+=overloadW*(max(0,excess+annual[t]+moveSavings[k][t])-max(0,excess));
            }
            if(optimistic>=best) return;
            for(int t=first;t<=last;++t) if(balance[t]+neg[k][t]>hi[t] || balance[t]+pos[k][t]<lo[t]) return;
            if(k==n) {
                for(int t=first;t<=min(h-1,last+1);++t) {
                    int excess=years[t].moves-years[t].budget;
                    moveCost+=overloadW*(max(0,excess+annual[t])-max(0,excess));
                }
                if(moveCost-allowance>=best) return;
                int score=trySteps(trial,false);
                if(score<best){best=score;winning=trial;}
                return;
            }
            visit(k+1,moveCost);
            const auto& item=items[k];size_t start=trial.size();
            trial.insert(trial.end(),item.steps.begin(),item.steps.end());
            for(int t=0;t<h;++t){balance[t]+=item.balance[t];annual[t]+=item.moves[t];}
            visit(k+1,moveCost+item.cost);
            for(int t=0;t<h;++t){balance[t]-=item.balance[t];annual[t]-=item.moves[t];}
            trial.resize(start);
        };
        visit(0,all[required].cost);
        if(best<0) trySteps(winning);
        return best;
    }

    vector<vector<vector<int>>> teams;
    vector<set<int>> pinned;
    void groupSearch(int passes) {
        int h=years.size();teams.resize(h);pinned.resize(h);
        for(int t=0;t<h;++t) {
            const auto& y=c.input.at("years")[t];
            for(auto it=y.at("fixed").begin();it!=y.at("fixed").end();++it) pinned[t].insert(c.studentId.at(it.key()));
            for(const auto& group:y.at("roommate_groups")) {
                vector<int> team;for(string id:group) team.push_back(c.studentId.at(id));
                teams[t].push_back(team);
            }
        }
        for(int pass=0;pass<passes;++pass) {
            vector<pair<int,int>> work;
            for(int t=0;t<h;++t) for(const auto& team:teams[t]) work.push_back({t,team.front()});
            shuffle(work.begin(),work.end(),rng);
            int checked=0,improved=0;
            for(auto e:work) {
                int t=e.first,i=e.second,a=years[t].room[i];
                if(pinned[t].count(i)) continue;
                auto doors=blockRooms[c.rooms[a].block];shuffle(doors.begin(),doors.end(),rng);
                for(int b:doors) {
                    a=years[t].room[i];if(a==b || !years[t].beds[b]) continue;
                    int l=pass%3==0?0:max(0,t-1),u=pass%3==0?h-1:min(h-1,t+1);
                    if(pass%3==2){l=t;u=t;}
                    ++checked;
                    if(bundlePair(a,b,l,u,i)<0) ++improved;
                }
            }
            cerr<<"Group pass "<<pass+1<<" room pairs="<<checked<<" improvements="<<improved<<" gain="<<-change<<"\n";
        }
    }

    struct Route { int cost,room; Choice steps; };
    // Move one department off a floor in the anchor year. Each student may
    // take a different destination and exchange with a different household.
    void clearFloor(int t,int d,int from,const vector<int>& doors,int width) {
        const auto& y=years[t];
        vector<int> residents;
        for(int r:blockRooms[c.rooms[doors.front()].block]) if(floor[r]==from)
            for(int i:y.people[r]) if(y.dept[i]==d) {
                if(y.locked[i]) return;
                residents.push_back(i);
            }
        if(residents.empty() || residents.size()>8) return;
        vector<vector<Route>> options;
        for(int i:residents) {
            int a=y.room[i];
            vector<Route> routes;
            for(int b:doors) {
                if(floor[b]==from || !y.beds[b] || (c.students[i].access && !c.rooms[b].access)) continue;
                vector<int> partners=y.people[b];
                if((int)partners.size()<y.beds[b]) partners.push_back(-1);
                Route best={100000000,b,{}};
                for(int j:partners) {
                    if(j>=0 && (y.locked[j] || y.dept[j]==d || (c.students[j].access && !c.rooms[a].access))) continue;
                    auto fits=[&](int k) {
                        const auto& row=years[k];
                        return row.room[i]==a && !row.locked[i] && (j<0?
                            (int)row.people[b].size()<row.beds[b] : row.room[j]==b && !row.locked[j]);
                    };
                    int l=t,u=t;
                    while(l && fits(l-1)) --l;
                    while(u+1<(int)years.size() && fits(u+1)) ++u;
                    // Breaking an intact stay can cost more than all the wishes
                    // in a room. Evaluate both the full stay and its subintervals.
                    for(int start=l;start<=t;++start) for(int end=t;end<=u;++end) {
                        Choice steps;
                        for(int k=start;k<=end;++k) steps.push_back({k,i,j,a,b});
                        int cost=trySteps(steps,false);
                        if(cost<best.cost) best={cost,b,steps};
                    }
                }
                if(!best.steps.empty()) routes.push_back(best);
            }
            stable_sort(routes.begin(),routes.end(),[](const Route& x,const Route& y){return x.cost<y.cost;});
            if(routes.empty()) return;
            if((int)routes.size()>width) routes.resize(width);
            options.push_back(routes);
        }
        // Keep distinct partial assignments. Score a combination only after
        // checking that its students and spare beds are compatible.
        stable_sort(options.begin(),options.end(),[](const vector<Route>& x,const vector<Route>& y){
            return x.front().cost>y.front().cost;
        });
        vector<Route> beam={{0,-1,{}}};int best=0;Choice winning;
        for(const auto& list:options) {
            vector<Route> next;
            for(const auto& partial:beam) for(const auto& r:list) {
                bool conflict=false;
                for(auto& x:partial.steps) for(auto& z:r.steps) if(x.t==z.t) {
                    if(x.i==z.i || x.i==z.j || x.j==z.i || (x.j>=0 && x.j==z.j)) conflict=true;
                }
                if(conflict) continue;
                // Several one-way moves can fill the same vacancy.
                for(auto& z:r.steps) if(z.j<0) {
                    int count=years[z.t].people[z.b].size()+1;
                    for(auto& x:partial.steps) if(x.t==z.t && x.j<0) count+=(x.b==z.b)-(x.a==z.b);
                    if(count>years[z.t].beds[z.b]) conflict=true;
                }
                if(conflict) continue;
                Choice trial=partial.steps;
                trial.insert(trial.end(),r.steps.begin(),r.steps.end());
                int score=trySteps(trial,false);
                if(score<best){best=score;winning=trial;}
                if(score<100000000)next.push_back({score,r.room,trial});
            }
            stable_sort(next.begin(),next.end(),[](const Route& x,const Route& y){return x.cost<y.cost;});
            if((int)next.size()>width) next.resize(width);
            beam.swap(next);if(beam.empty()) break;
        }
        if(best<0) trySteps(winning);
    }

    void allFloors(int width) {
        int goals=0,improving=0;
        for(int t=0;t<(int)years.size();++t) for(const auto& rooms:blockRooms) {
            const auto& y=years[t];set<int> levels;
            for(int r:rooms)levels.insert(floor[r]);
            for(int f:levels) for(int d=0;d<(int)y.floorCount.size();++d) {
                if(!y.floorCount[d][f] || y.floorCount[d][f]>8) continue;
                vector<int> doors;
                for(int r:rooms) if(floor[r]!=f && y.floorCount[d][floor[r]]) doors.push_back(r);
                if(doors.empty())continue;
                shuffle(doors.begin(),doors.end(),rng);++goals;
                int old=change;clearFloor(t,d,f,doors,width);improving+=change<old;
            }
        }
        cerr<<"Building-wide goals="<<goals<<" improving="<<improving<<" gain="<<-change<<"\n";
    }
    void multiRoom(int count,int width,int offset) {
        auto ranked=regions();int examined=0,success=0;
        for(int n=offset;n<min((int)ranked.size(),offset+count);++n) {
            const Region g=ranked[n];vector<int> doors;
            for(int r:blockRooms[g.block]) if(floor[r]==g.floor1 || floor[r]==g.floor2) doors.push_back(r);
            shuffle(doors.begin(),doors.end(),rng);
            for(int t=g.first;t<=g.first+1;++t) for(int f:{g.floor1,g.floor2}) {
                int other=f==g.floor1?g.floor2:g.floor1;
                const auto& y=years[t];
                for(int d=0;d<(int)y.floorCount.size();++d) {
                    if(y.floorCount[d][f]<1 || y.floorCount[d][f]>8 || !y.floorCount[d][other]) continue;
                    int old=change;
                    clearFloor(t,d,f,doors,width);++examined;
                    if(change<old) ++success;
                }
            }
        }
        cerr<<"Floor consolidation goals="<<examined<<" improving="<<success<<" gain="<<-change<<"\n";
    }

    // Permute room assignments around an intake-order break. When a member of
    // a cycle graduates, the remaining members can keep exchanging rooms.
    // Each year's multiset of rooms and each student's building stay fixed.
    void rotateIntake(int start,const vector<int>& ids) {
        int n=ids.size();if(n<2) return;
        vector<int> order(n);for(int k=0;k<n;++k) order[k]=k;
        int best=0;Choice winning;
        while(next_permutation(order.begin(),order.end())) {
            Choice steps;
            for(int t=start;t<(int)years.size();++t) {
                const auto& y=years[t];vector<char> seen(n);
                bool eligible=true;
                size_t before=steps.size();
                for(int k=0;k<n;++k) if(!seen[k]) {
                    map<int,vector<int>> live;
                    for(int j=k;!seen[j];j=order[j]) {
                        seen[j]=true;int i=ids[j],r=y.room[i];
                        if(r>=0 && !y.locked[i]) live[c.rooms[r].block].push_back(i);
                    }
                    for(auto& row:live) {
                        const auto& members=row.second;
                        for(int j=0;j<(int)members.size();++j) {
                            int i=members[j],a=y.room[i],b=y.room[members[(j+1)%members.size()]];
                            if(a==b) continue;
                            if(c.students[i].access && !c.rooms[b].access){eligible=false;break;}
                            steps.push_back({t,i,-1,a,b});
                        }
                    }
                }
                if(!eligible) break;
                if(steps.size()==before) continue;
                int cost=trySteps(steps,false);
                if(cost<best){best=cost;winning=steps;}
            }
        }
        if(best<0) trySteps(winning);
    }

    void intakeSearch(int passes) {
        for(int pass=0;pass<passes;++pass) {
            int probes=0,success=0;
            vector<pair<int,int>> breaks;
            for(int t=0;t<(int)years.size();++t) {
                const auto& y=years[t];
                for(int i=0;i<(int)y.room.size();++i) if(y.nextId[i]>=0 && edge(y.room[i],y.room[y.nextId[i]]))
                    breaks.push_back({t,i});
            }
            shuffle(breaks.begin(),breaks.end(),rng);
            for(auto e:breaks) {
                int t=e.first,i=e.second;const auto& y=years[t];int j=y.nextId[i];
                int a=y.room[i],b=y.room[j];
                if(c.rooms[a].block!=c.rooms[b].block || !edge(a,b))continue;
                vector<int> extras;
                for(int r:blockRooms[c.rooms[a].block]) {
                    if(r!=a && r!=b && edge(a,r) && edge(r,b))continue;
                    for(int k:y.people[r]) if(k!=i && k!=j && !y.locked[k]) extras.push_back(k);
                }
                // Adjacent students can bring their check-in sequence with them.
                for(int k:{y.prevId[i],y.nextId[j]}) if(k>=0 && !y.locked[k] && c.rooms[y.room[k]].block==c.rooms[a].block)
                    extras.push_back(k);
                sort(extras.begin(),extras.end());extras.erase(unique(extras.begin(),extras.end()),extras.end());
                shuffle(extras.begin(),extras.end(),rng);
                stable_sort(extras.begin(),extras.end(),[&](int x,int z) {
                    auto rank=[&](int k) {
                        int r=y.room[k];int old=t?years[t-1].room[k]:previous[k];
                        int score=(old<0 || !y.beds[old])*2+(y.dept[k]==y.dept[i]);
                        return score;
                    };
                    return rank(x)>rank(z);
                });
                vector<int> ids={i,j};
                for(int k:extras) {ids.push_back(k);if(ids.size()==5) break;}
                int old=change;rotateIntake(t,ids);++probes;success+=change<old;
            }
            cerr<<"Intake pass "<<pass+1<<" windows="<<probes<<" improving="<<success<<" gain="<<-change<<"\n";
        }
    }

    void sweep(Region g,int budget,int limit) {
        vector<int> rooms;
        for(int r:blockRooms[g.block]) if(floor[r]==g.floor1 || floor[r]==g.floor2) rooms.push_back(r);
        vector<pair<int,int>> pairs;
        for(int a:rooms) for(int b:rooms) if(a<b) pairs.push_back({a,b});
        shuffle(pairs.begin(),pairs.end(),rng);
        long long tried=0;int old=change;
        auto start=chrono::steady_clock::now();
        for(int k=0;k<min(budget,(int)pairs.size());++k) solvePair(g.first,pairs[k].first,pairs[k].second,limit,tried);
        double sec=chrono::duration<double>(chrono::steady_clock::now()-start).count();
        cerr<<c.blocks[g.block].id<<" firstYear="<<years[g.first].year<<" floor="<<g.floor1
            <<" candidates="<<tried<<" gain="<<old-change<<" seconds="<<sec<<"\n";
    }
};

int main(int argc,char** argv) {
    if(argc<6) {
        cerr<<"planner input.json start.json output.json seed building width\n"
            <<"planner input.json start.json output.json seed intake passes\n";
        cerr<<"planner input.json start.json output.json seed floors regions width offset\n"
            <<"planner input.json start.json output.json seed groups passes\n"
            <<"planner input.json start.json output.json seed pairs budget residents regions offset\n";
        return 1;
    }
    ifstream in(argv[1]),checkpoint(argv[2]); Json data,plan;in>>data;checkpoint>>plan;
    Campus campus(data);campus.readSurveys();
    PairSearch search(campus,plan,stoi(argv[4]));
    long long base=search.totalLoss();
    string mode=argv[5];
    if(mode=="groups" && argc==7) {
        search.groupSearch(stoi(argv[6]));
    } else if(mode=="building" && argc==7) {
        search.allFloors(stoi(argv[6]));
    } else if(mode=="intake" && argc==7) {
        search.intakeSearch(stoi(argv[6]));
    } else if(mode=="floors" && argc==9) {
        search.multiRoom(stoi(argv[6]),stoi(argv[7]),stoi(argv[8]));
    } else if(mode=="pairs" && argc==10) {
        int budget=stoi(argv[6]),limit=stoi(argv[7]),regions=stoi(argv[8]),offset=stoi(argv[9]);
        vector<Region> order,rest;set<int> blocks;
        for(Region g:search.regions()) {
            if(blocks.insert(g.block).second && blocks.size()<=3) order.push_back(g);
            else rest.push_back(g);
        }
        order.insert(order.end(),rest.begin(),rest.end());
        for(int k=offset;k<min((int)order.size(),offset+regions);++k) search.sweep(order[k],budget,limit);
    } else return 1;
    search.exportPlan(plan);
    PairSearch verify(campus,plan,0);
    if(verify.totalLoss()!=base+search.change) throw runtime_error("Incremental score mismatch");
    ofstream out(argv[3]);out<<plan.dump();cerr<<"loss="<<base+search.change<<"\n";
    return out?0:1;
}
