// g++ -O3 -std=c++11 -I . problem_168/best/stay.cpp -o stay
#include "../search/room_pairs/campus.h"
#include "ranking_search.h"
#include <chrono>
#include <tuple>
#include <unordered_map>

struct StaySearch : RankingSearch {
    using RankingSearch::RankingSearch;
    struct Stay { int id, room, last; };
    struct Pattern {
        int mask, cost;
        unsigned long long floors;
    };
    struct Door {
        int room, original=0, cap=0;
        vector<Pattern> choices;
        vector<int> fees;
        vector<unsigned long long> levels;
        vector<vector<int>> fixed;
        vector<int> affected;
        int minFill=0;
    };
    vector<Stay> group;
    vector<Door> doors;
    vector<int> local, nextMask, bestAssignment, assignment, minRest, peerEdges;
    vector<int> prevDoor, nextDoor;
    int first, last, all, best, nodes, maxNodes;
    long long tested=0, patterns=0, leaves=0, expanded=0;
    int improved=0;
    int bit(int i) const { return 1<<i; }
    int count(int x) const { return __builtin_popcount((unsigned)x); }

    // People in a room may graduate in different years. Hold a bed only
    // for the part of the horizon that a person actually spends there.
    int lastYear(int t,int i) const {
        int a=years[t].room[i];
        while(t+1<(int)years.size() && years[t+1].room[i]==a) ++t;
        return t;
    }
    bool eligible(int t,int i) const {
        int r=years[t].room[i];
        if(r<0 || (t?years[t-1].room[i]:previous[i])==r) return false;
        int stop=lastYear(t,i);
        for(int k=t;k<=stop;++k) if(years[k].locked[i]) return false;
        return true;
    }
    int peerDistance(int a,int b) const {
        return peerW*((floor[a]!=floor[b])+(suite[a]!=suite[b])+(c.rooms[a].block!=c.rooms[b].block));
    }
    // Price only links to residents outside the region. A link internal to
    // the region is charged once, when the second room is chosen.
    int fixedPrice(int j,int r) const {
        const Stay& s=group[j];int i=s.id;
        if(c.students[i].access && !c.rooms[r].access) return 1000000;
        auto path=itinerary(i);vector<int> old(years.size()),now(years.size());
        int price=-itineraryCost(i,path,old);
        for(int k=first;k<=s.last;++k) {
            const auto& y=years[k];path[k]=r;
            if(!y.beds[r])return 1000000;
            if(y.offered[i]>=0 && y.offered[i]!=r)price+=offerW;
            int a=y.prevId[i],b=y.nextId[i];
            if(a>=0 && local[a]<0)price+=edge(y.room[a],r);
            if(b>=0 && local[b]<0)price+=edge(r,y.room[b]);
            for(int p:peers[i]) if(y.room[p]>=0 && (local[p]<0 || group[local[p]].last<k))
                price+=peerDistance(r,y.room[p]);
        }
        price+=itineraryCost(i,path,now);
        for(int k=first;k<=min(s.last+1,(int)years.size()-1);++k) {
            int excess=years[k].moves-years[k].budget;
            price+=overloadW*(max(0,excess+now[k]-old[k])-max(0,excess));
        }
        return price;
    }
    // Precompute the unchanged roommates and the department floors which
    // would go unused if all the selected stays were removed.
    void prepareDoor(Door& door) {
        const int r=door.room;int n=group.size();
        door.fixed.resize(last+1);door.levels.resize(n);door.fees.resize(n);
        door.cap=years[first].beds[r];
        for(int t=first;t<=last;++t) {
            const auto& y=years[t];
            for(int i:y.people[r]) if(local[i]<0 || group[local[i]].last<t) {
                door.fixed[t].push_back(i);
                door.affected.push_back(i);
            }
        }
        door.cap-=door.fixed[first].size();
        sort(door.affected.begin(),door.affected.end());
        door.affected.erase(unique(door.affected.begin(),door.affected.end()),door.affected.end());
        for(int j=0;j<n;++j) {
            if(group[j].room==r)door.original|=bit(j);
            door.fees[j]=fixedPrice(j,r);
        }
    }
    // Each bit represents a (year, department) that needs a new floor.
    // Bit positions are local to one physical floor.
    bool prepareFloors() {
        int previousFloor=-1;
        map<pair<int,int>,int> level;
        for(auto& door:doors) {
            int f=floor[door.room];
            if(f!=previousFloor) {level.clear();previousFloor=f;}
            for(int j=0;j<(int)group.size();++j) {
                for(int t=first;t<=group[j].last;++t) {
                    const auto& y=years[t];int d=y.dept[group[j].id];
                    int remaining=y.floorCount[d][f];
                    for(auto s:group) if(t<=s.last && floor[s.room]==f && y.dept[s.id]==d)--remaining;
                    if(remaining)continue;
                    auto key=make_pair(t,d);
                    if(!level.count(key)) {int index=level.size();if(index>=64)return false;level[key]=index;}
                    door.levels[j]|=1ULL<<level[key];
                }
            }
        }
        return true;
    }

    // Generate a column for a possible room roster over the entire interval.
    // Temporarily install the roster to call the same survey rules as the
    // checker, including lost roommates immediately after a closure.
    int priceRoster(Door& door,int mask) {
        int r=door.room,b=c.rooms[r].block,fee=0;
        for(int bits=mask;bits;bits&=bits-1)fee+=door.fees[__builtin_ctz(bits)];
        if(fee>=1000000)return 1000000;
        for(int t=first;t<=last;++t) {
            int beds=years[t].beds[r]-int(door.fixed[t].size());
            for(int bits=mask;bits;bits&=bits-1)beds-=group[__builtin_ctz(bits)].last>=t;
            if(beds<0)return 1000000;
        }
        for(int t=first;t<=last;++t) {
            auto& y=years[t];swap(y.people[r],door.fixed[t]);
            // Someone assigned elsewhere still counts as an active former roommate.
            for(int k=door.original & ~mask;k;k&=k-1) {
                const Stay& s=group[__builtin_ctz(k)];
                if(t<=s.last)y.room[s.id]=c.rooms.size();
            }
            for(int bits=mask;bits;bits&=bits-1) {
                const auto& s=group[__builtin_ctz(bits)];if(s.last<t)continue;
                y.room[s.id]=r;y.people[r].push_back(s.id);
            }
            bool wasEmpty=door.fixed[t].empty(),empty=y.people[r].empty();
            if(wasEmpty!=empty && y.beds[r]>=3) {
                int gap=y.readyTarget[b]-y.ready[b];
                fee+=readyW*(max(0,gap+int(wasEmpty)-int(empty))-max(0,gap));
            }
            if(wasEmpty!=empty)for(int k:roomJobs[r]) {
                const auto& job=jobs[k];if(t<job.first || t>job.last)continue;
                bool other=false;
                for(int v=job.first;v<=job.last;++v) if(v!=t && !job.occupancy[v])other=true;
                if(!other && job.occupancy[t]==(int)door.fixed[t].size())
                    fee+=repairW*(int(wasEmpty)-int(empty));
            }
        }
        auto survey=[&](int i,int end) {
            int bad=unhappyYears[i],delta=0;
            for(int t=first;t<=end;++t) {
                if(years[t].room[i]!=r)continue;
                bool missed=false;
                delta+=wishCost(t,i,&missed)-years[t].wish[i];
                bad+=int(missed)-int(years[t].unhappy[i]);
            }
            if(end+1<(int)years.size() && c.survey[i].keep && years[end].room[i]==r &&
               years[end+1].room[i]>=0 && !years[end+1].beds[r]) {
                bool missed=false;
                delta+=wishCost(end+1,i,&missed)-years[end+1].wish[i];
                bad+=int(missed)-int(years[end+1].unhappy[i]);
            }
            return delta+unhappyW*(max(0,bad-1)-max(0,unhappyYears[i]-1));
        };
        for(int i:door.affected)fee+=survey(i,last);
        for(int bits=mask;bits;bits&=bits-1) {
            const auto& s=group[__builtin_ctz(bits)];fee+=survey(s.id,s.last);
        }
        for(int t=first;t<=last;++t) {
            auto& y=years[t];
            for(int bits=mask;bits;bits&=bits-1) {
                const auto& s=group[__builtin_ctz(bits)];
                if(t<=s.last){y.room[s.id]=s.room;y.people[r].pop_back();}
            }
            for(int k=door.original & ~mask;k;k&=k-1) {
                const Stay& s=group[__builtin_ctz(k)];
                if(t<=s.last)y.room[s.id]=s.room;
            }
            swap(y.people[r],door.fixed[t]);
        }
        return fee;
    }
    void generate(Door& door,int start,int left,int mask,unsigned long long levels) {
        if(count(mask)>=door.minFill) {
            int cost=priceRoster(door,mask);
            if(cost<1000000)door.choices.push_back({mask,cost,levels});
        }
        if(!left)return;
        for(int k=start;k<(int)group.size();++k)if(door.fees[k]<1000000)
            generate(door,k+1,left-1,mask|bit(k),levels|door.levels[k]);
    }

    // Process rooms from left to right. A successor of someone in this
    // room may still avoid a break in the next room, if it is adjacent.
    int transition(int a, const Pattern& p, int left, int pending,
                   unsigned long long used, int& wait, unsigned long long& levels) {
        int after=left^p.mask, placed=all^left;
        int breaks=count(pending&after)+count(nextMask[p.mask]&placed);
        wait=nextMask[p.mask]&after;
        int r=doors[a].room;
        int next=a+1<(int)doors.size()?doors[a+1].room:-1;
        if(next!=nextDoor[r]) {breaks+=count(wait);wait=0;}
        levels=used|p.floors;
        int cost=p.cost+orderW*breaks+floorW*__builtin_popcountll(p.floors & ~used);
        if(next<0 || floor[next]!=floor[r])levels=0;
        for(int k=p.mask;k;k&=k-1) {
            int j=__builtin_ctz(k);
            assignment[j]=r;
            for(int z=placed&peerEdges[j];z;z&=z-1) {
                int q=__builtin_ctz(z);
                int span=min(group[j].last,group[q].last)-first+1;
                cost+=span*peerDistance(r,assignment[q]);
            }
        }
        return cost;
    }
    int initialCost() {
        int value=0,left=all,pending=0;
        unsigned long long used=0;
        for(int a=0;a<(int)doors.size();++a) {
            for(const Pattern& p:doors[a].choices) if(p.mask==doors[a].original) {
                value+=transition(a,p,left,pending,used,pending,used);
                left^=p.mask;
                break;
            }
        }
        return value;
    }
    // Subtract a constant per room and per resident. Every feasible cover
    // pays the same constants, so the remaining nonnegative costs give a bound.
    void reduceCosts() {
        int n=group.size();
        vector<int> price(n,1000000);
        for(auto& d:doors) {
            int m=1000000;
            for(auto& p:d.choices)m=min(m,p.cost);
            for(auto& p:d.choices) {
                p.cost-=m;
                for(int k=p.mask;k;k&=k-1) {
                    int j=__builtin_ctz(k);
                    price[j]=min(price[j],p.cost/count(p.mask));
                }
            }
        }
        for(auto& d:doors) {
            for(auto& p:d.choices)
                for(int k=p.mask;k;k&=k-1)p.cost-=price[__builtin_ctz(k)];
            sort(d.choices.begin(),d.choices.end(),[](const Pattern& x,const Pattern& y) {
                if(x.cost!=y.cost)return x.cost<y.cost;
                return x.mask>y.mask;
            });
        }
    }
    vector<unordered_map<unsigned long long,int>> memo;
    bool independent;
    vector<int> finalIndex;
    void search(int a,int left,int pending,unsigned long long levels,int value) {
        if(value>=best || nodes>=maxNodes)return;
        if(a==(int)doors.size()) {
            if(!left) {best=value;bestAssignment=assignment;++leaves;}
            return;
        }
        if(a+1==(int)doors.size()) {
            int index=finalIndex[left];
            if(index<0)return;
            const Pattern& p=doors[a].choices[index];
            int wait;
            unsigned long long next;
            int cost=transition(a,p,left,pending,levels,wait,next);
            search(a+1,0,0,0,value+cost);
            return;
        }
        if(independent && levels<(1ULL<<(64-2*group.size()))) {
            unsigned long long key=((levels<<group.size())|pending)<<group.size()|left;
            auto& row=memo[a];
            auto found=row.find(key);
            if(found!=row.end() && found->second<=value)return;
            row[key]=value;
        }
        ++nodes;
        for(const Pattern& p:doors[a].choices) {
            if(value+p.cost>=best || nodes>=maxNodes)break;
            if((p.mask&left)!=p.mask || count(left^p.mask)>minRest[a+1])continue;
            unsigned long long nextLevels;
            int wait;
            int cost=transition(a,p,left,pending,levels,wait,nextLevels);
            search(a+1,left^p.mask,wait,nextLevels,value+cost);
        }
    }
    // One bit per stay. A feasible partition assigns each selected person
    // once, even if the proposed changes form a long exchange cycle.
    vector<Step> solve(const vector<int>& rooms,int noise) {
        int n=group.size();
        int m=rooms.size();
        if(n<2 || m<2)return {};
        ++tested;
        all=bit(n)-1;
        last=first;
        for(int j=0;j<n;++j) {
            local[group[j].id]=j;
            last=max(last,group[j].last);
        }
        doors.clear();doors.resize(m);
        minRest.assign(m+1,0);
        for(int a=m-1;a>=0;--a) {
            doors[a].room=rooms[a];
            prepareDoor(doors[a]);
            minRest[a]=minRest[a+1]+doors[a].cap;
        }
        if(!prepareFloors())return {};
        for(auto& d:doors) {
            if(noise)for(int& fee:d.fees)if(fee<1000000)fee+=int(rng()%(2*noise+1))-noise;
            d.minFill=max(0,n-minRest[0]+d.cap);
            generate(d,0,d.cap,0,0);
            patterns+=d.choices.size();
            if(d.choices.empty())return {};
        }
        independent=true;
        peerEdges.assign(n,0);nextMask.assign(all+1,0);
        for(int j=0;j<n;++j) {
            int id=group[j].id;
            for(int p:peers[id])if(local[p]>=0) {
                peerEdges[j]|=bit(local[p]);
                independent=false;
            }
            int q=years[first].nextId[id];
            if(q>=0 && local[q]>=0)nextMask[bit(j)]=bit(local[q]);
        }
        for(int k=1;k<=all;++k)nextMask[k]=nextMask[k&-k]|nextMask[k&(k-1)];
        reduceCosts();
        finalIndex.assign(all+1,-1);
        for(int j=0;j<(int)doors.back().choices.size();++j)
            finalIndex[doors.back().choices[j].mask]=j;
        assignment.resize(n);
        best=initialCost();
        bestAssignment.clear();
        nodes=0;memo.clear();memo.resize(m);
        search(0,all,0,0,0);
        expanded+=nodes;
        vector<Step> steps;
        if(!bestAssignment.empty())for(int j=0;j<n;++j) {
            auto s=group[j];
            if(s.room==bestAssignment[j])continue;
            for(int t=first;t<=s.last;++t)steps.push_back({t,s.id,-1,s.room,bestAssignment[j]});
        }
        return steps;
    }

    // Bias future choices toward neighborhoods with recent, verified gains.
    // Sampling every arm remains possible even after a long dry spell.
    enum Area { Run, Corridor, SparseFloor, SurveyRoom, Bridge, OneEnd };
    int adaptiveArea() {
        const int modes[]={Run,Corridor,Bridge,OneEnd};
        double weights[4];
        for(int k=0;k<4;++k) {
            int m=modes[k];
            weights[k]=double(orderW+gain[m])/(100+trials[m]);
        }
        discrete_distribution<int> choose(weights,weights+4);
        return modes[choose(rng)];
    }
    int trials[6]={},gain[6]={};

    struct Target { int t,i,mode; };
    void init() {
        local.assign(c.students.size(),-1);
        prevDoor.assign(c.rooms.size(),-1);
        nextDoor=prevDoor;
        for(auto& rooms:blockRooms) {
            sort(rooms.begin(),rooms.end(),[&](int a,int b) {
                return make_pair(floor[a],c.rooms[a].position)<make_pair(floor[b],c.rooms[b].position);
            });
            for(int k=1;k<(int)rooms.size();++k) {
                int a=rooms[k-1],b=rooms[k];
                if(!edge(a,b)) {nextDoor[a]=b;prevDoor[b]=a;}
            }
        }
    }
    vector<Target> targets(int mode) {
        vector<Target> list;
        for(int t=0;t<(int)years.size();++t) {
            const auto& y=years[t];
            set<pair<int,int>> seen;
            for(int i=0;i<(int)c.students.size();++i) {
                if(!eligible(t,i))continue;
                int r=y.room[i],j=y.nextId[i];
                if(mode<2) {
                    if(j>=0 && edge(r,y.room[j]))list.push_back({t,i,mode});
                } else if(mode==2) {
                    int d=y.dept[i],f=floor[r];
                    if(y.floorCount[d][f]<=8 && seen.insert({d,f}).second)
                        list.push_back({t,i,mode});
                } else {
                    bool unhappy=false;
                    for(int k=t;k<=lastYear(t,i);++k)
                        for(int p:years[k].people[r])if(years[k].wish[p])unhappy=true;
                    if(unhappy)list.push_back({t,i,mode});
                }
            }
        }
        shuffle(list.begin(),list.end(),rng);
        return list;
    }

    // Select a broken intake run, its physical neighbors, a sparse floor,
    // or a room with an unmet survey preference. Keep the building fixed.
    vector<Step> region(Target target,int limit,int noise) {
        first=target.t;
        auto& y=years[first];
        int i=target.i,r=y.room[i],b=c.rooms[r].block,d=y.dept[i];
        if(!eligible(first,i))return {};
        group.clear();
        vector<int> rooms;
        auto addRoom=[&](int a) {
            if(find(rooms.begin(),rooms.end(),a)==rooms.end())rooms.push_back(a);
        };
        auto add=[&](int p) {
            if(p<0 || (int)group.size()>=limit || !eligible(first,p))return;
            int a=y.room[p];
            if(c.rooms[a].block!=b || local[p]>=0)return;
            local[p]=group.size();
            group.push_back({p,a,lastYear(first,p)});addRoom(a);
        };
        auto open=[&](int a) {
            if(a<0 || c.rooms[a].block!=b || !y.beds[a])return;
            if((int)y.people[a].size()<y.beds[a])addRoom(a);
            vector<int> people=y.people[a];
            sort(people.begin(),people.end());
            for(int p:people)add(p);
        };
        add(i);
        if(target.mode<2 || target.mode==Bridge || target.mode==OneEnd) {
            int j=y.nextId[i];
            add(j);
            if(target.mode==1) {
                open(nextDoor[r]);open(prevDoor[y.room[j]]);
                open(r);open(y.room[j]);
            }
            if(target.mode==OneEnd) {
                if(rng()%2) {open(r);open(nextDoor[r]);}
                else {open(y.room[j]);open(prevDoor[y.room[j]]);}
            }
            // Release both sides of two breaks in the same intake. The second
            // break may be far away in ID order but share a physical floor.
            if(target.mode==Bridge) {
                vector<int> cuts;
                int p=i;
                while(y.prevId[p]>=0)p=y.prevId[p];
                for(;y.nextId[p]>=0;p=y.nextId[p]) {
                    int q=y.nextId[p];
                    if(p==i || !edge(y.room[p],y.room[q]))continue;
                    if(floor[y.room[p]]==floor[y.room[j]] || floor[y.room[q]]==floor[r])
                        cuts.push_back(p);
                }
                if(!cuts.empty()) {
                    int x=cuts[rng()%cuts.size()],z=y.nextId[x];
                    add(x);add(z);
                    for(int k:{i,j,x,z})open(y.room[k]);
                }
            }
            int a=y.prevId[i],z=y.nextId[j];
            while((int)group.size()<limit && (a>=0 || z>=0)) {
                if(a>=0 && (z<0 || rng()%2)) {add(a);a=y.prevId[a];}
                else {add(z);z=y.nextId[z];}
            }
        } else {
            vector<pair<int,int>> candidates;
            if(target.mode==2) {
                for(int a:blockRooms[b])if(floor[a]==floor[r])
                    for(int p:y.people[a])if(y.dept[p]==d)add(p);
            } else open(r);
            for(int a:blockRooms[b]) {
                if(!y.beds[a] || (target.mode==2 && floor[a]==floor[r]))continue;
                int available=y.beds[a]-int(y.people[a].size());
                int similar=0;
                for(int p:y.people[a]) {
                    available+=eligible(first,p);
                    similar+=d==y.dept[p];
                }
                if(!available || !y.floorCount[d][floor[a]])continue;
                int rank=similar*2+available+int(rng()%10);
                candidates.push_back({-rank,a});
            }
            sort(candidates.begin(),candidates.end());
            for(auto q:candidates) {
                open(q.second);
                if((int)group.size()>=limit || rooms.size()>=7)break;
            }
        }
        if(rooms.size()<7) {
            vector<int> extra;
            for(int a:rooms)for(int q:{prevDoor[a],nextDoor[a]})
                if(q>=0 && (int)y.people[q].size()<y.beds[q])extra.push_back(q);
            shuffle(extra.begin(),extra.end(),rng);
            int cap=rooms.size()+2;
            for(int a:extra)if((int)rooms.size()<cap)addRoom(a);
        }
        sort(rooms.begin(),rooms.end(),[&](int a,int z) {
            return make_pair(floor[a],c.rooms[a].position)<make_pair(floor[z],c.rooms[z].position);
        });
        auto steps=solve(rooms,noise);
        for(auto s:group)local[s.id]=-1;
        return steps;
    }

    // Short annealing walks are local. Undo every step after the last
    // best plan, including neutral exchanges that depend on a worse plan.
    int walk(Target target,int limit,int noise,bool adaptive) {
        int begin=change,record=change;
        vector<vector<Step>> undo;
        vector<int> anchors;
        const auto& y=years[target.t];
        anchors.push_back(target.i);
        int a=target.i,b=target.i;
        for(int k=0;k<limit/2;++k) {
            if(a>=0)a=y.prevId[a];
            if(b>=0)b=y.nextId[b];
            if(a>=0)anchors.push_back(a);
            if(b>=0 && y.nextId[b]>=0)anchors.push_back(b);
        }
        for(int k=0;k<8;++k) {
            int center=k==0 || k==7 ? target.i : anchors[rng()%anchors.size()];
            int radius=limit-int(rng()%3);
            int shake=k<3?noise:(k<6?1:0);
            int area=adaptive?adaptiveArea():int(rng()%2);
            ++trials[area];
            auto steps=region({target.t,center,area},radius,shake);
            if(steps.empty())continue;
            int delta=trySteps(steps,false);
            if(delta>0) {
                double temperature=orderW*(7-k)/14.0;
                if(k>=6 || delta>=1000000 || uniform_real_distribution<double>(0,1)(rng)>=exp(-delta/temperature))
                    continue;
                ++uphill;
            }
            trySteps(steps,true,true);
            if(change<=record) {
                if(change<record && !undo.empty())++rescued;
                gain[area]+=record-change;
                record=change;
                undo.clear();
            } else {
                reverse(steps.begin(),steps.end());
                for(auto& s:steps)swap(s.a,s.b);
                undo.push_back(steps);
            }
        }
        while(!undo.empty()) {
            trySteps(undo.back(),true,true);
            undo.pop_back();
        }
        if(change!=record)throw runtime_error("Annealing rollback failed");
        return record-begin;
    }
    int uphill=0,rescued=0;

    void run(int mode,int rounds,int limit,int budget,int noise) {
        init();
        auto start=chrono::steady_clock::now();
        for(int pass=0;pass<rounds;++pass) {
            vector<Target> list=targets(mode>=4?1:mode);
            int begin=change,success=0,neutral=0;
            for(int k=0;k<(int)list.size() && (budget==0 || k<budget);++k) {
                if(mode>=4) {
                    if(walk(list[k],limit,noise,mode==5)<0)++success;
                    continue;
                }
                auto steps=region(list[k],limit,noise);
                if(steps.empty())continue;
                int delta=trySteps(steps);
                if(delta<0) {++success;++improved;}
                if(delta==0)++neutral;
            }
            double sec=chrono::duration<double>(chrono::steady_clock::now()-start).count();
            cerr<<"pass "<<pass+1<<" mode "<<mode<<" targets "<<list.size()
                <<" regions "<<tested<<" patterns "<<patterns<<" nodes "<<expanded
                <<" leaves "<<leaves<<" improved "<<success<<" tied "<<neutral
                <<" uphill "<<uphill<<" recovered "<<rescued<<" delta "<<change-begin<<" total "<<change<<" seconds "<<sec<<endl;
        }
        if(mode==5)for(int k:{Run,Corridor,Bridge,OneEnd})
            cerr<<"area "<<k<<" attempts "<<trials[k]<<" gain "<<gain[k]<<endl;
    }
};

int main(int argc,char** argv) {
    if(argc<5) {
        cerr<<"usage: stay INPUT START OUTPUT SEED [mode passes size targets nodes noise]"<<endl;
        return 1;
    }
    int size=argc>7?stoi(argv[7]):12;
    if(size<4 || size>20) {
        cerr<<"Search group size must be between 4 and 20"<<endl;
        return 1;
    }
    Json data,plan;
    ifstream(argv[1])>>data;
    ifstream(argv[2])>>plan;
    Campus campus(data);
    campus.readSurveys();
    StaySearch s(campus,plan,stoi(argv[4]));
    long long before=s.totalLoss();
    s.maxNodes=argc>9?stoi(argv[9]):5000;
    s.run(argc>5?stoi(argv[5]):0,argc>6?stoi(argv[6]):1,size,
          argc>8?stoi(argv[8]):0,argc>10?stoi(argv[10]):0);
    s.exportPlan(plan);
    RankingSearch check(campus,plan,0);
    long long after=check.totalLoss();
    cerr<<"original "<<before<<" rebuilt "<<after<<" incremental "<<before+s.change<<endl;
    if(after!=before+s.change || after>before)return 2;
    ofstream out(argv[3]);
    out<<plan.dump()<<'\n';
    return out?0:3;
}
