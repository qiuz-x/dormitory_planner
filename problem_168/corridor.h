#pragma once
// A search variable is a full stay. One mask describes every stay in a room.
#include "ranking_search.h"
#include <cstdint>
#include <array>

using Mask=uint64_t;
Mask bit(int j) {return Mask(1)<<j;}
int first(Mask x) {return __builtin_ctzll(x);}
int pop(Mask x) {return __builtin_popcountll(x);}
const int INF=1000000;

struct Corridor : RankingSearch {
    using RankingSearch::RankingSearch;
    bool track=false,lookAhead=false,guided=false;
    bool cycles=false;
    int priority=-1;
    vector<Step> logbook;
    struct Stay {int id,lo,hi,home;};
    struct Door {
        int r;
        Mask people=0,allowed=0;
        vector<int> free,fee;
        vector<vector<int>> fixed;
    };
    struct Entry {Mask mask=0;int mark=-1,fee=0;};
    struct Link {int a,b,weight;};
    vector<Entry> cache;
    vector<Door> doors;
    vector<Stay> stays;
    vector<int> left,right,roomAt,local,place,best,earlier,later;
    vector<vector<Link>> links;
    vector<Mask> present,avoid;
    int cutoff=24;
    int focus=-1,extra=0,friendA=-1,friendB=-1;
    // A long stay with an unavoidable night conflict is rarely a useful bridge.
    int conflict(int i,int j) const {
        const auto& x=c.survey[i];
        const auto& y=c.survey[j];
        bool late=x.hour>=0 && y.hour>x.hour;
        int w=0;
        if(x.hour>=0 && y.hour>=0 && x.tolerance>=0 && abs(x.hour-y.hour)>x.tolerance)w+=x.bedtimeCost;
        if(x.dark && late && y.light)w+=x.darkCost;
        if(x.quiet && (y.noise || (late && y.sound)))w+=x.quietCost;
        if(x.privateStudy && y.hosts)w+=x.studyCost;
        return w;
    }
    int clock=0,lo,hi;

    int pick(int n) {return rng()%n;}
    int dist(int a,int b) const {
        return (floor[a]!=floor[b])+(suite[a]!=suite[b])+(c.rooms[a].block!=c.rooms[b].block);
    }
    bool active(int i,int k) const {
        int a=local[i];
        return a>=0 && stays[a].lo<=k && k<=stays[a].hi;
    }
    void add(int t,int i) {
        if(local[i]>=0 || stays.size()>=62)return;
        int r=years[t].room[i],a=t,b=t;
        while(a && years[a-1].room[i]==r)--a;
        while(b+1<(int)years.size() && years[b+1].room[i]==r)++b;
        if(!a && previous[i]==r)return;
        for(int k=a;k<=b;++k)if(years[k].locked[i])return;
        local[i]=stays.size();
        stays.push_back({i,a,b,r});
        lo=min(lo,a);hi=max(hi,b);
    }
    // Only proposals use these prices. trySteps always charges the
    // original weights, even during a guided search.
    virtual int orderPrice(int i,int r,int q) const {
        return (i==focus?1+extra:1)*edge(r,q);
    }
    virtual int offerPrice(int,int i) const {
        return (i==friendA && friendB<0 ? 1+extra:1)*offerW;
    }
    virtual int weight(int i,int j) const {
        if((i==friendA && j==friendB) || (i==friendB && j==friendA))return peerW*(1+extra);
        return peerW;
    }
    int fixedCost(Stay s,int r) const {
        int i=s.id,fee=0;
        if(c.students[i].access && !c.rooms[r].access)return INF;
        for(int k=s.lo;k<=s.hi;++k) {
            const auto& y=years[k];
            if(!y.beds[r] || !y.floorCount[y.dept[i]][floor[r]])return INF;
            if(y.offered[i]>=0 && y.offered[i]!=r)fee+=offerPrice(k,i);
            int a=y.prevId[i],b=y.nextId[i];
            if(a>=0 && !active(a,k))fee+=orderPrice(a,y.room[a],r);
            if(b>=0 && !active(b,k))fee+=orderPrice(i,r,y.room[b]);
            for(int p:peers[i])if(y.room[p]>=0 && !active(p,k))fee+=weight(i,p)*dist(r,y.room[p]);
        }
        if(s.hi+1<(int)years.size() && years[s.hi+1].room[i]>=0) {
            auto path=itinerary(i);
            vector<int> counts(years.size());
            for(int k=s.lo;k<=s.hi;++k)path[k]=r;
            fee+=itineraryCost(i,path,counts);
        }
        return fee;
    }
    void setup() {
        int n=stays.size();
        present.assign(years.size(),0);place.resize(n);
        earlier.assign(n,-1);later=earlier;links.clear();links.resize(n);
        for(int j=0;j<n;++j) {
            Stay s=stays[j];int i=s.id;
            place[j]=roomAt[s.home];
            doors[place[j]].people|=bit(j);
            for(int k=s.lo;k<=s.hi;++k) {
                present[k]|=bit(j);
                const auto& y=years[k];
                int q=y.nextId[i];
                if(q>=0 && active(q,k)) {
                    int v=local[q];later[j]=v;earlier[v]=j;
                    links[j].push_back({j,v,0});links[v].push_back({j,v,0});
                }
                for(int p:peers[i])if(p>i && active(p,k)) {
                    int v=local[p];
                    int w=weight(i,p);
                    links[j].push_back({j,v,w});links[v].push_back({j,v,w});
                }
            }
        }
        avoid.assign(n,0);
        for(int i=0;i<n;++i)for(int j=0;j<i;++j) {
            const auto& a=stays[i];const auto& b=stays[j];
            int overlap=min(a.hi,b.hi)-max(a.lo,b.lo)+1;
            if(a.home==b.home || overlap<=0)continue;
            int cost=conflict(a.id,b.id)+conflict(b.id,a.id);
            if(cost && overlap*cost+(overlap-1)*unhappyW>=cutoff) {
                avoid[i]|=bit(j);avoid[j]|=bit(i);
            }
        }
        for(auto& d:doors) {
            int r=d.r;
            d.fixed.resize(hi+1);d.free.resize(hi+1);
            for(int k=lo;k<=hi;++k) {
                auto& y=years[k];
                for(int i:y.people[r])if(!active(i,k))d.fixed[k].push_back(i);
                d.free[k]=y.beds[r]-int(d.fixed[k].size());
            }
            for(int j=0;j<n;++j) {
                Stay s=stays[j];int cost=fixedCost(s,r);
                for(int k=s.lo;k<=s.hi;++k)if(!d.free[k])cost=INF;
                if(cost<INF && s.home!=r) {
                    int conflicts=0;
                    for(int k=s.lo;k<=s.hi;++k)for(int i:d.fixed[k])
                        conflicts+=conflict(s.id,i)+conflict(i,s.id);
                    if(conflicts>=cutoff)cost=INF;
                }
                if(cost<INF)d.allowed|=bit(j);
                d.fee.push_back(cost);
            }
        }
    }
    // The same roster recurs many times in a walk. Cache the full mask, so
    // collisions in the fixed-size table only cause another calculation.
    int roomPrice(int a,Mask mask) {
        int mark=clock*64+a;
        uint64_t key=(mask+uint64_t(a+1)*11995408973635179863ULL)*11400714819323198485ULL;
        Entry& e=cache[(key^(key>>31))&(cache.size()-1)];
        if(e.mark==mark && e.mask==mask)return e.fee;
        e.mark=mark;e.mask=mask;e.fee=INF;
        auto& d=doors[a];
        if(mask & ~d.allowed)return INF;
        for(int k=lo;k<=hi;++k)if(pop(mask&present[k])>d.free[k])return INF;
        int r=d.r,fee=0,b=c.rooms[r].block;
        for(Mask v=mask;v;v&=v-1)fee+=d.fee[first(v)];
        int bad[32],person[32],size=0;
        for(int k=lo;k<=hi;++k) {
            auto& y=years[k];
            y.people[r].swap(d.fixed[k]);
            int old=y.people[r].size();
            for(Mask v=mask&present[k];v;v&=v-1) {
                int i=stays[first(v)].id;
                y.room[i]=r;y.people[r].push_back(i);
            }
            for(int i:y.people[r]) {
                bool unhappy=false;
                fee+=(i==priority?4:1)*(wishCost(k,i,&unhappy)-y.wish[i]);
                int delta=int(unhappy)-int(y.unhappy[i]);
                // The next survey uses this roster when a block closes.
                if(lookAhead && k+1<int(years.size()) && !years[k+1].beds[r] && c.survey[i].keep) {
                    bool missed=false;
                    fee+=wishCost(k+1,i,&missed)-years[k+1].wish[i];
                    delta+=int(missed)-int(years[k+1].unhappy[i]);
                }
                if(!delta)continue;
                int u=0;
                while(u<size && person[u]!=i)++u;
                if(u==size) {person[size]=i;bad[size++]=unhappyYears[i];}
                fee+=unhappyW*(max(0,bad[u]+delta-1)-max(0,bad[u]-1));
                bad[u]+=delta;
            }
            int change=int(d.fixed[k].empty())-int(y.people[r].empty());
            if(change) {
                int gap=y.readyTarget[b]-y.ready[b];
                if(y.beds[r]>=3) {
                    // At the exact vacancy target, moving a vacancy should be neutral.
                    if(cycles)fee+=change*(gap==0?readyW/2:gap>0?readyW:0);
                    else fee+=readyW*(max(0,gap+change)-max(0,gap));
                }
                for(int v:roomJobs[r]) {
                    const auto& job=jobs[v];
                    if(k<job.first || k>job.last || job.occupancy[k]!=int(d.fixed[k].size()))continue;
                    bool other=false;
                    for(int z=job.first;z<=job.last;++z)if(z!=k && !job.occupancy[z])other=true;
                    if(!other)fee+=repairW*change;
                }
            }
            y.people[r].resize(old);
            y.people[r].swap(d.fixed[k]);
            for(Mask v=mask&present[k];v;v&=v-1) {
                auto s=stays[first(v)];y.room[s.id]=s.home;
            }
        }
        return e.fee=fee;
    }

    int linkCost(Mask changed) const {
        int fee=0;
        for(Mask v=changed;v;v&=v-1) {
            int j=first(v);
            for(auto l:links[j]) {
                if(j==l.b && (changed&bit(l.a)))continue;
                int r=doors[place[l.a]].r,q=doors[place[l.b]].r;
                fee+=l.weight ? l.weight*dist(r,q) : orderPrice(stays[l.a].id,r,q);
            }
        }
        return fee;
    }
    // Price both moving endpoints in one pass through their links.
    int swapDelta(Mask moved,int a,int b) const {
        int delta=0;
        for(Mask v=moved;v;v&=v-1) {
            int j=first(v);
            for(auto p:links[j]) {
                if(j==p.b && (moved&bit(p.a)))continue;
                int u=place[p.a],w=place[p.b];
                int r=doors[u].r,q=doors[w].r;
                if(moved&bit(p.a))u=u==a?b:a;
                if(moved&bit(p.b))w=w==a?b:a;
                int x=doors[u].r,y=doors[w].r;
                if(p.weight)delta+=p.weight*(dist(x,y)-dist(r,q));
                else {
                    int i=stays[p.a].id;
                    delta+=orderPrice(i,x,y)-orderPrice(i,r,q);
                }
            }
        }
        return delta;
    }
    map<int,vector<array<int,256>>> temperatures;
    void exchange(int a,int b,Mask moved) {
        doors[a].people^=moved;doors[b].people^=moved;
        for(Mask v=moved;v;v&=v-1)place[first(v)]^=a^b;
    }
    int select(Mask mask) {
        int offset=pick(pop(mask));
        while(offset--)mask&=mask-1;
        return first(mask);
    }
    void walk(int sweeps,int heat) {
        int n=stays.size(),m=doors.size();
        if(n<2 || m<2)return;
        ++clock;setup();
        vector<int> fee(m);
        for(int a=0;a<m;++a)fee[a]=roomPrice(a,doors[a].people);
        // Equal intervals make a cycle possible even when all rooms are full.
        vector<Mask> compatible(n,0);
        if(cycles)for(int i=0;i<n;++i)for(int j=0;j<n;++j)
            if(stays[i].lo==stays[j].lo && stays[i].hi==stays[j].hi)compatible[i]|=bit(j);
        best=place;
        int energy=0,record=0;
        // Cool to zero and finish with three greedy sweeps.
        auto& table=temperatures[heat];
        if(table.empty()) {
            table.resize(24);
            for(int j=0;j<24;++j) {
                double temp=heat*max(0,21-j)/21.0;
                for(int k=0;k<256;++k)table[j][k]=int(-temp*log((k+0.5)/256.0));
            }
        }
        for(int cycle=0;cycle<24;++cycle) {
            const auto& threshold=table[cycle];
            for(int it=0;it<sweeps;++it) {
                int i=pick(n),a=place[i],b=pick(m);
                int j=pick(2)?earlier[i]:later[i];
                if(friendA>=0 && pick(7)==0) {
                    int u=local[friendA],v=friendB>=0?local[friendB]:-1;
                    if(v>=0 && pick(2))swap(u,v);
                    if(u>=0 && v>=0) {
                        i=u;a=place[i];b=place[v];j=-1;
                        int target=doors[b].r;
                        int other=pick(2)?left[target]:right[target];
                        if(other>=0 && suite[target]==suite[other] && roomAt[other]>=0 && pick(2))b=roomAt[other];
                    }
                }
                if(j>=0 && pick(4)) {
                    int r=doors[place[j]].r;
                    int target=pick(2)?r:(j==earlier[i]?right[r]:left[r]);
                    if(target>=0 && roomAt[target]>=0)b=roomAt[target];
                }
                if(a==b || !(doors[b].allowed&bit(i)))continue;
                Mask x=doors[a].people,y=doors[b].people,move=bit(i);
                Mask group=y&compatible[i];
                if(group && !pick(4)) {
                    int u=select(group),w=pick(m);
                    if(w!=a && w!=b && (doors[w].allowed&bit(u))) {
                        Mask z=doors[w].people;
                        Mask back=z&compatible[i]&doors[a].allowed;
                        if(back) {
                            int v=select(back);
                            Mask xb=bit(i),yb=bit(u),zb=bit(v);
                            if((avoid[i]&(y^yb)) || (avoid[u]&(z^zb)) || (avoid[v]&(x^xb)))continue;
                            int fa=roomPrice(a,x^xb^zb),fb=roomPrice(b,y^yb^xb),fw=roomPrice(w,z^zb^yb);
                            int delta=fa+fb+fw-fee[a]-fee[b]-fee[w]-linkCost(xb|yb|zb);
                            exchange(a,b,xb);exchange(b,w,yb);exchange(w,a,zb);
                            delta+=linkCost(xb|yb|zb);
                            if(delta>0 && delta>threshold[pick(256)]) {
                                exchange(w,a,zb);exchange(b,w,yb);exchange(a,b,xb);
                            } else {
                                energy+=delta;fee[a]=fa;fee[b]=fb;fee[w]=fw;
                                if(energy<=record) {best=place;record=energy;}
                            }
                            continue;
                        }
                    }
                }
                if(y && pick(4))move|=bit(select(group && pick(2)?group:y));
                if(!pick(6)) {
                    Mask z=x|y;
                    move|=z & (Mask(rng())<<32 | rng());
                }
                if((x&move&~doors[b].allowed) || (y&move&~doors[a].allowed))continue;
                bool bad=false;
                for(Mask v=move;v;v&=v-1) {
                    int u=first(v);
                    if(avoid[u]&((x&bit(u)?y:x)&~move)) {bad=true;break;}
                }
                if(bad)continue;
                int fb=roomPrice(b,y^move);
                if(fb>=INF)continue;
                int fa=roomPrice(a,x^move);
                if(fa>=INF)continue;
                int delta=fa+fb-fee[a]-fee[b]+swapDelta(move,a,b);
                if(delta>0 && delta>threshold[pick(256)])continue;
                exchange(a,b,move);
                energy+=delta;fee[a]=fa;fee[b]=fb;
                if(energy<=record) {best=place;record=energy;}
            }
        }
        vector<Step> steps;
        for(int j=0;j<n;++j) {
            auto s=stays[j];int r=doors[best[j]].r;
            if(s.home==r)continue;
            for(int k=s.lo;k<=s.hi;++k)steps.push_back({k,s.id,-1,s.home,r});
        }
        if(steps.empty())return;
        int delta=trySteps(steps,!guided);
        if(guided) {
            if(delta>extra*orderW)return;
            trySteps(steps,true,true);
        }
        if(guided || (track && delta<=0))logbook.insert(logbook.end(),steps.begin(),steps.end());
    }
    struct Target {int year,person,room;};
    // Start at a broken link and expand along the intake sequence and the hall.
    void region(Target task,int width,int sweeps,int heat,const vector<int>* reference=nullptr) {
        int t=task.year,seed=task.person;
        const auto& y=years[t];
        int r=y.room[seed],q=task.room;
        if(q<0) {
            q=y.room[y.nextId[seed]];
            if(!edge(r,q))return;
        }
        if(c.rooms[r].block!=c.rooms[q].block)return;
        lo=hi=t;
        doors.clear();stays.clear();
        auto open=[&](int a) {
            if(a<0 || (int)doors.size()>=width || roomAt[a]>=0 || !y.beds[a])return;
            roomAt[a]=doors.size();
            doors.emplace_back();doors.back().r=a;
        };
        open(r);open(q);
        if(reference) {
            // Follow displaced residents to their rooms in the other plan.
            // Leave space for neighbours on the original corridor.
            auto follow=[&](int i) {
                int a=(*reference)[i];
                if(a>=0 && c.rooms[a].block==c.rooms[r].block)open(a);
            };
            follow(seed);
            int mate=task.room<0?y.nextId[seed]:friendB;
            if(mate>=0)follow(mate);
            for(int a=0;a<int(doors.size()) && int(doors.size())<width-3;++a) {
                int before=doors.size();
                for(int i:y.people[doors[a].r]) {
                    follow(i);
                    if(int(doors.size())>before)break;
                }
            }
        }
        open(right[r]);open(left[q]);
        if(task.room>=0) {open(left[r]);open(right[q]);}
        if(friendB>=0) {
            for(int i:{friendA,friendB}) {
                for(int j:{y.prevId[i],y.nextId[i]})if(j>=0)open(y.room[j]);
            }
        }
        int p=seed,z=task.room>=0?seed:y.nextId[seed];
        int radius=1+pick(width/2);
        for(int d=0;d<radius;++d) {
            if(p>=0)p=y.prevId[p];
            if(z>=0)z=y.nextId[z];
            if(p>=0)open(y.room[p]);
            if(z>=0)open(y.room[z]);
        }
        for(int a=0;a<(int)doors.size();++a) {
            int s=doors[a].r;
            open(left[s]);open(right[s]);
        }
        for(auto& d:doors) {
            auto ids=years[t].people[d.r];sort(ids.begin(),ids.end());
            for(int i:ids)add(t,i);
        }
        for(int dist=1;dist<(int)years.size();++dist)for(int k:{t-dist,t+dist}) {
            if(k<0 || k>=(int)years.size())continue;
            for(auto& d:doors)for(int i:years[k].people[d.r])add(k,i);
        }
        walk(sweeps,heat);
        for(auto& d:doors)roomAt[d.r]=-1;
        for(auto s:stays)local[s.id]=-1;
    }
    void init() {
        local.assign(c.students.size(),-1);
        roomAt.assign(c.rooms.size(),-1);
        left=right=roomAt;cache.resize(1<<15);
        for(auto& rooms:blockRooms)for(int a:rooms)for(int b:rooms)
            if(a!=b && !edge(a,b)) {left[b]=a;right[a]=b;}
    }
};
