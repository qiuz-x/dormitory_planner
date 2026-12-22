#include "../problem_168/optimizer.h"
struct PairRows : Optimizer {
    using Optimizer::Optimizer;
    struct State {
        int a,b;   // assigned prefixes
        int x,y;   // students entering the most recent room
        int cost,parent;
        int used,here; // other residents assigned, and the ones in the last room
    };
    int trials=0,improved=0,neutral=0;
    vector<vector<int>> byFloor;
    void prepare() {
        init();cycles=lookAhead=true;
        byFloor.resize(*max_element(floor.begin(),floor.end())+1);
        for(int r=0;r<int(floor.size());++r)byFloor[floor[r]].push_back(r);
        for(auto& u:byFloor)sort(u.begin(),u.end(),[&](int a,int b){return c.rooms[a].position<c.rooms[b].position;});
    }
    // Bound the cost of unfinished work. Ignore internal links and let
    // every remaining resident choose the cheapest seat independently.
    int refund(int t,int i) {
        auto& y=years[t];
        return y.wish[i]+(y.unhappy[i] && unhappyYears[i]>1 ? unhappyW : 0);
    }
    int studentBound(int j) {
        Stay s=stays[j];
        int price=INF;
        for(auto& d:doors)price=min(price,d.fee[j]);
        for(int k=s.lo;k<=s.hi;++k)price-=refund(k,s.id);
        if(s.hi+1<int(years.size()) && c.survey[s.id].keep)price-=refund(s.hi+1,s.id);
        return price;
    }
    // Credit all survey costs of fixed occupants and any possible saving
    // from emptying the room, even if the savings cannot occur together.
    int roomBound(const Door& d) {
        int r=d.r,b=c.rooms[r].block,saving=0;
        for(int t=lo;t<=hi;++t) {
            auto& y=years[t];
            for(int i:d.fixed[t]) {
                saving+=refund(t,i);
                if(t+1<int(years.size()) && !years[t+1].beds[r] && c.survey[i].keep)
                    saving+=refund(t+1,i);
            }
            if(!d.fixed[t].empty() || y.people[r].empty())continue;
            if(y.beds[r]>=3 && y.ready[b]<=y.readyTarget[b])saving+=readyW;
            for(int v:roomJobs[r]) {
                const auto& j=jobs[v];
                if(t<j.first || t>j.last || j.occupancy[t]!=int(y.people[r].size()))continue;
                if(*min_element(j.occupancy.begin()+j.first,j.occupancy.begin()+j.last+1)>0)saving+=repairW;
            }
        }
        return -saving;
    }
    // A department can leave a floor only if everyone there is in the window.
    // Each mask covers one department in one year, on both floors together.
    vector<Mask> removable[2];
    void countFloors() {
        int f[]={floor[doors.front().r],floor[doors.back().r]};
        for(auto& v:removable)v.clear();
        if(f[0]==f[1])return;
        Mask start=0;
        for(int j=0;j<int(stays.size());++j)if(floor[stays[j].home]==f[0])start|=bit(j);
        for(int k=lo;k<=hi;++k) {
            auto& y=years[k];
            map<int,Mask> group;
            for(Mask w=present[k];w;w&=w-1) {
                int j=first(w);
                group[y.dept[stays[j].id]]|=bit(j);
            }
            for(auto p:group)for(int a=0;a<2;++a) {
                int n=y.floorCount[p.first][f[a]];
                if(n && n==pop(p.second&(a?~start:start)))removable[a].push_back(p.second);
            }
        }
    }
    // At the end of floor one, charge the extra distance for each
    // peer link with exactly one endpoint already assigned.
    int crossing(Mask placed) const {
        int cost=0;
        for(Mask m:removable[0])if(m&placed)cost+=floorW;
        for(Mask m:removable[1])if(m&~placed)cost+=floorW;
        for(Mask w=placed;w;w&=w-1) {
            int j=first(w);
            for(auto e:links[j]) {
                int other=j==e.a?e.b:e.a;
                if(!(placed&bit(other)))cost+=e.weight;
            }
        }
        return cost;
    }
    // A and B are two ordered intake runs. One or two additional residents
    // can fit into any room, independently of these two runs.
    // A state also remembers how many students from each entered the last room.
    // Two small masks mark the extra residents already placed and those in the last room.
    // This suffices to charge directed order edges and two-room suite links.
    void solve(int t,int last,int n,int m,int flexible) {
        ++trials;
        ++clock;
        setup();
        int rooms=doors.size(),base=1;
        vector<int> capacity(rooms);
        // Every intake stay overlaps the interval [t,last].
        vector<int> rem(rooms+1);
        for(int k=rooms-1;k>=0;--k) {
            int free=doors[k].free[t];
            for(int z=t+1;z<=last;++z)free=min(free,doors[k].free[z]);
            free=min(free,pop(doors[k].allowed));
            capacity[k]=free;
            rem[k]=rem[k+1]+free;
            base=max(base,free+1);
        }
        countFloors();
        int total=n+m+flexible,subsets=1<<flexible;
        int limit=linkCost(bit(total)-1)+floorW*int(removable[0].size()+removable[1].size());
        vector<int> tail(rooms+1),prefixFee(total+1);
        for(int j=0;j<total;++j)prefixFee[j+1]=prefixFee[j]+studentBound(j);
        for(int k=rooms-1;k>=0;--k) {
            if(doors[k].people)limit+=roomPrice(k,doors[k].people);
            tail[k]=tail[k+1]+roomBound(doors[k]);
        }
        auto bound=[&](int k,int a,int b,int used) {
            int fee=tail[k]+prefixFee[n]-prefixFee[a]+prefixFee[n+m]-prefixFee[n+b];
            for(int j=0;j<flexible;++j)if(!(used&(1<<j)))
                fee+=prefixFee[n+m+j+1]-prefixFee[n+m+j];
            return fee;
        };
        vector<vector<State>> dp(rooms+1);
        vector<int> index((n+1)*(m+1)*base*base*subsets*subsets,-1);
        dp[0].push_back({0,0,0,0,0,-1,0,0});
        auto prefix=[&](int a,int b,int u){return (bit(a)-1)|(bit(n+b)-bit(n))|(Mask(u)<<(n+m));};
        auto encode=[&](int a,int b,int x,int y,int u,int z) {
            return ((((a*(m+1)+b)*base+x)*base+y)*subsets+u)*subsets+z;
        };
        for(int k=0;k<rooms;++k) {
            int r=doors[k].r,q=k?doors[k-1].r:-1;
            bool adjacent=k && !edge(q,r), together=k && suite[q]==suite[r];
            bool cut=k+1<rooms && floor[r]!=floor[doors[k+1].r];
            auto& dest=dp[k+1];
            for(int h=0;h<int(dp[k].size());++h) {
                auto s=dp[k][h];
                Mask used=prefix(s.a,s.b,s.used), last=used^prefix(s.a-s.x,s.b-s.y,s.used^s.here);
                for(int z=0;z<subsets;++z) {
                    if(z&s.used)continue;
                    int occupied=s.used|z;
                    int cap=capacity[k]-pop(z);
                    int need=total-s.a-s.b-pop(occupied)-rem[k+1];
                    for(int x=max(0,need-m+s.b);x<=cap && x+s.a<=n;++x)
                    for(int y=max(0,need-x);x+y<=cap && y+s.b<=m;++y) {
                        int a=s.a+x,b=s.b+y;
                        Mask mask=used^prefix(a,b,occupied);
                        if(mask & ~doors[k].allowed)continue;
                        int price=mask || doors[k].people ? roomPrice(k,mask) : 0;
                        if(price>=INF)continue;
                        int cost=s.cost+price;
                        for(Mask w=mask;w;w&=w-1) {
                            int j=first(w);
                            for(Link e:links[j]) {
                                int other=j==e.a?e.b:e.a;
                                if(!(used&bit(other)))continue;
                                bool near=last&bit(other);
                                if(e.weight) {
                                    if(!near || !together)cost+=e.weight;
                                } else if(j==e.a || !near || !adjacent) {
                                    cost+=orderW;
                                    if(stays[e.a].id==focus)cost+=extra*orderW;
                                }
                            }
                        }
                        if(cut)cost+=crossing(used|mask);
                        if(cost+bound(k+1,a,b,occupied)>limit)continue;
                        int key=encode(a,b,x,y,occupied,z);
                        int& at=index[key];
                        if(at>=0 && (dest[at].cost<cost || (dest[at].cost==cost && pick(2))))continue;
                        if(at<0) {at=dest.size();dest.emplace_back();}
                        dest[at]={a,b,x,y,cost,h,occupied,z};
                    }
                }
            }
            if(dest.empty())return;
            for(auto s:dest)index[encode(s.a,s.b,s.x,s.y,s.used,s.here)]=-1;
        }
        int end=0;
        for(int j=1;j<int(dp.back().size());++j)if(dp.back()[j].cost<dp.back()[end].cost)end=j;
        vector<Step> steps;
        for(int k=rooms-1;k>=0;--k) {
            int r=doors[k].r;
            auto s=dp[k+1][end];end=s.parent;
            Mask mask=prefix(s.a,s.b,s.used)^prefix(s.a-s.x,s.b-s.y,s.used^s.here);
            for(;mask;mask&=mask-1) {
                Stay z=stays[first(mask)];
                if(z.home!=r)for(int u=z.lo;u<=z.hi;++u)steps.push_back({u,z.id,-1,z.home,r});
            }
        }
        if(steps.empty())return;
        // Verify the complete plan delta, including changes shared by several rooms.
        int delta=trySteps(steps,!guided);
        if(!guided && !delta)++neutral;
        if(guided && delta<=extra*orderW) {
            trySteps(steps,true,true);
            logbook=steps;
        }
    }
    void window(int t,const vector<int>& levels,const vector<int>& a,const vector<int>& b,const vector<int>& extraBeds={}) {
        if(a.empty() && b.empty())return;
        int initial=change;
        logbook.clear();
        lo=hi=t;stays.clear();doors.clear();
        for(int i:a)add(t,i);
        for(int i:b)add(t,i);
        for(int i:extraBeds)add(t,i);
        if(stays.size()==a.size()+b.size()+extraBeds.size()) {
            int last=hi;
            for(auto s:stays)last=min(last,s.hi);
            for(int f:levels)for(int r:byFloor[f]) {
                if(!years[t].beds[r])continue;
                bool has=true;
                for(int k=t;k<=last;++k)if(int(years[k].people[r].size())>=years[k].beds[r]) {has=false;break;}
                for(int i:years[t].people[r])if(local[i]>=0)has=true;
                if(!has)continue;
                roomAt[r]=doors.size();
                doors.emplace_back();doors.back().r=r;
            }
            solve(t,last,a.size(),b.size(),extraBeds.size());
            // Keep the cache marks of windows larger than 64 rooms distinct.
            clock+=doors.size()/64;
            for(auto& d:doors)roomAt[d.r]=-1;
        }
        for(Stay z:stays)local[z.id]=-1;
        if(change>initial) {
            int root=focus;
            focus=-1;extra=0;
            settle(initial);
            focus=root;extra=strength;
        }
        if(change<initial)++improved;
        else if(!logbook.empty())++neutral;
    }
    bool movable(int t,int i) const {
        int r=years[t].room[i];
        for(int k=t;k<int(years.size()) && years[k].room[i]==r;++k)
            if(years[k].locked[i])return false;
        return t || previous[i]!=r;
    }
    // With a nonnegative helper count, also consider breaks on a single
    // floor. Nearby residents can yield a bed anywhere along either row.
    int helpers=-1;
    bool target(int a,int b) const {
        return helpers<0 ? floor[a]!=floor[b] : edge(a,b)!=0;
    }
    void extend(int t,int root,int f,int g,const vector<int>& a,const vector<int>& b) {
        vector<int> levels={f},extraBeds;
        if(f!=g)levels.push_back(g);
        if(helpers>0) {
            auto& y=years[t];
            int r=y.room[root],q=y.room[y.nextId[root]];
            for(int room:{right[r],left[q],r,q})if(room>=0) {
                for(int i:y.people[room]) {
                    if(find(a.begin(),a.end(),i)!=a.end() || find(b.begin(),b.end(),i)!=b.end())continue;
                    if(find(extraBeds.begin(),extraBeds.end(),i)!=extraBeds.end())continue;
                    int k=t;
                    while(k && years[k-1].room[i]==room)--k;
                    if(movable(k,i))extraBeds.push_back(i);
                }
            }
            if(!extraBeds.empty()) {
                swap(extraBeds.front(),extraBeds[pick(min(4,int(extraBeds.size())))]);
                // For a second person, prefer to free a different room.
                if(helpers>1 && extraBeds.size()>1) {
                    for(int j=1;j<int(extraBeds.size());++j) {
                        if(y.room[extraBeds[j]]==y.room[extraBeds[0]])continue;
                        swap(extraBeds[1],extraBeds[j]);
                        break;
                    }
                }
                if(int(extraBeds.size())>helpers)extraBeds.resize(helpers);
            }
        }
        window(t,levels,a,b,extraBeds);
    }
    // Grow a directed sequence on either side of an order break. The other
    // sequence supplies beds near its endpoints, possibly on the other floor.
    void bridge(int t,int i,int round) {
        auto& y=years[t];
        int j=y.nextId[i];
        int a=y.room[i],b=y.room[j];
        int f=floor[a],g=floor[b];
        if(!target(a,b) || c.rooms[a].block!=c.rooms[b].block)return;
        focus=i;extra=strength;
        int len=round?4+pick(11):15;
        auto run=[&](int h,bool forward) {
            vector<int> v;
            for(int k=0;k<len && h>=0 && movable(t,h);++k) {
                int p=forward?y.prevId[h]:y.nextId[h];
                if(k && (forward?edge(y.room[p],y.room[h]):edge(y.room[h],y.room[p])))break;
                v.push_back(h);
                h=forward?y.nextId[h]:y.prevId[h];
            }
            if(!forward)reverse(v.begin(),v.end());
            return v;
        };
        auto u=run(i,false),v=run(j,true);
        // A sequence can straddle the cut. Both floor orders matter.
        int passes=round || f==g ? 1 : 2;
        bool flip=round ? round%2==0 : pick(2);
        for(int p=0;p<passes;++p) {
            if(flip)extend(t,i,f,g,u,v);
            else extend(t,i,g,f,u,v);
            flip=!flip;
            a=y.room[i];b=y.room[j];
            if(!edge(a,b) || floor[a]!=f || floor[b]!=g)return;
            // The repair may have moved part of a sequence to a third floor.
            u=run(i,false);
            v=run(j,true);
        }
        vector<int> row=u;
        row.insert(row.end(),v.begin(),v.end());
        vector<int> near;
        for(int q:{right[a],left[b],a,b})if(q>=0)for(int h:y.people[q]) {
            if(c.students[h].first==y.year && movable(t,h) && find(row.begin(),row.end(),h)==row.end())
                near.push_back(h);
        }
        if(near.empty())return;
        int h=near[pick(near.size())];
        auto c1=run(h,false),c2=run(h,true);
        c1.insert(c1.end(),c2.begin()+1,c2.end());
        vector<int> other;
        for(int p:c1)if(find(row.begin(),row.end(),p)==row.end())other.push_back(p);
        if(other.empty())return;
        if(pick(2))swap(f,g);
        extend(t,i,f,g,row,other);
    }
    void visit(int t,int f,int round) {
        auto& y=years[t];
        vector<int> ids;
        // A bed fixed in a later year also locks the current uninterrupted stay.
        for(int r:byFloor[f])for(int i:y.people[r])
            if(c.students[i].first==y.year && movable(t,i))ids.push_back(i);
        if(ids.size()<2)return;
        sort(ids.begin(),ids.end());
        vector<vector<int>> runs;
        int limit=round?14+pick(18):31,prev=-1;
        for(int i:ids) {
            bool split=prev<0 || y.nextId[prev]!=i || int(runs.back().size())>=limit;
            if(!split && edge(y.room[prev],y.room[i])) {
                if(!round || pick(3)==0 || c.rooms[y.room[prev]].position>c.rooms[y.room[i]].position)split=true;
            }
            if(split)runs.emplace_back();
            runs.back().push_back(i);prev=i;
        }
        vector<pair<int,int>> tasks;
        int n=runs.size();
        for(int i=0;i<n;++i)for(int j=i+1;j<=n;++j)tasks.emplace_back(i,j);
        shuffle(tasks.begin(),tasks.end(),rng);runs.emplace_back();
        for(auto p:tasks)window(t,{f},runs[p.first],runs[p.second]);
    }
    void run(int rounds,string stop,string block) {
        prepare();
        guided=strength>0;steps=860;depth=14;
        vector<pair<int,int>> tasks;
        if(!guided)for(int f=0;f<int(byFloor.size());++f) {
            auto& rooms=byFloor[f];
            if(rooms.empty() || (block!="all" && c.blocks[c.rooms[rooms.front()].block].id!=block))continue;
            for(int t=0;t<int(years.size());++t)tasks.emplace_back(t,f);
        }
        for(int k=0;k<rounds;++k) {
            if(guided) {
                tasks.clear();
                for(int t=0;t<int(years.size());++t) {
                    auto& y=years[t];
                    for(int i=0;i<int(y.room.size());++i)if(y.nextId[i]>=0) {
                        int a=y.room[i],b=y.room[y.nextId[i]];
                        if(!target(a,b))continue;
                        if(block=="all" || block==c.blocks[c.rooms[a].block].id)tasks.emplace_back(t,i);
                    }
                }
            }
            shuffle(tasks.begin(),tasks.end(),rng);
            for(auto p:tasks) {
                if(ifstream(stop))return;
                if(guided)bridge(p.first,p.second,k);
                else visit(p.first,p.second,k);
            }
            cerr<<"round "<<k<<" trials "<<trials<<" improved "<<improved<<" neutral "<<neutral<<" gain "<<-change<<endl;
        }
    }
};
int main(int argc,char** argv) {
    Json data,plan;
    ifstream(argv[1])>>data;ifstream(argv[2])>>plan;
    Campus c(data);c.readSurveys();
    PairRows s(c,plan,stoi(argv[4]));
    s.strength=argc>8?stoi(argv[8]):0;
    if(argc>9)s.helpers=stoi(argv[9]);
    auto initial=s.totalLoss();
    s.run(stoi(argv[5]),argv[6],argc>7?argv[7]:"all");
    s.finish(plan,initial);
    ofstream(argv[3])<<plan.dump()<<'\n';
    return 0;
}
