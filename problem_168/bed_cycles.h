#pragma once
#include "ranking_search.h"

// One vertex releases consecutive stays that consume a single bed at a time.
// An arc moves these stays into the beds freed by the next vertex.
struct BedCycles : RankingSearch {
    using RankingSearch::RankingSearch;
    enum { INF=10000000 };
    struct Stay {int id,room,lo,hi;};
    struct Chain {
        int room;
        vector<int> stays;
        int shift=0,refund=0,relief=0;
        vector<int> through;
    };
    struct Arc {int to,cost;};
    vector<Stay> stays;
    vector<Chain> groups;
    vector<vector<int>> prices;
    vector<int> roomIndex;
    vector<vector<Arc>> edges;
    vector<int> scratch,marked,delta;
    vector<char> used;
    vector<int> limit,dist,queue;
    vector<char> queued;
    vector<vector<int>> path;
    int nYears,cutoff;
    int maxDepth=10, tieRate=6;
    bool local=false,staged=false;
    long long tests=0,wins=0;

    // A change now can also restore a former roommate after a closure.
    // Include that possible saving in the pruning bound.
    int future(int t,int r,int i) const {
        if(t+1==nYears || !c.survey[i].keep)return 0;
        const auto& next=years[t+1];
        if(next.beds[r] || !next.unhappy[i])return 0;
        return min(c.survey[i].keepCost,next.wish[i])+(unhappyYears[i]>1?unhappyW:0);
    }

    // Filling one spare room and freeing another in the same block cancel.
    // At the target, use the same intermediate price in both directions.
    int sparePrice(const SearchYear& y,int r) const {
        int b=c.rooms[r].block;
        int target=y.readyTarget[b];
        if(y.beds[r]<3 || !target || y.ready[b]>target)return 0;
        return y.ready[b]<target?readyW:readyW/2;
    }

    int residentAt(const vector<int>& parts,int t) const {
        for(int k:parts)if(stays[k].lo<=t && t<=stays[k].hi)return stays[k].id;
        return -1;
    }

    // A job needs one vacant year anywhere in its window. Charge it once.
    int repairChange(const Chain& out,const vector<int>& incoming) const {
        int fee=0;
        for(int j:roomJobs[out.room]) {
            const auto& job=jobs[j];
            bool before=false,after=false;
            for(int t=job.first;t<=job.last;++t) {
                int count=job.occupancy[t];
                if(count==0)before=true;
                if(residentAt(out.stays,t)>=0)--count;
                if(residentAt(incoming,t)>=0)++count;
                if(count==0)after=true;
            }
            fee+=repairW*(int(before)-int(after));
        }
        return fee;
    }

    // A potential only rebalances the estimates. Its terms cancel on a cycle.
    void prepare(Chain& x) {
        int r=x.room;
        vector<int> release(nYears,-1);
        for(int k:x.stays) {
            auto s=stays[k];int i=s.id;
            if(!s.lo && previous[i]==r) {
                auto& y=years[0];
                x.shift+=moveW+(y.transfer[i]?0:openW)+(y.moves>=y.budget?overloadW:0);
            }
            int bad=0;
            for(int t=s.lo;t<=s.hi;++t) {
                release[t]=i;
                auto& y=years[t];
                x.refund+=y.wish[i]+future(t,r,i);bad+=y.unhappy[i];
                if(y.floorCount[y.dept[i]][floor[r]]==1)x.shift-=floorW;
            }
            x.refund+=unhappyW*min(bad,max(0,unhappyYears[i]-1));
        }
        x.shift-=x.refund;
        // through[t] is the last consecutive year with a free bed from t.
        x.through.resize(nYears);
        int last=nYears-1;
        for(int t=nYears-1;t>=0;--t) {
            auto& y=years[t];
            if(release[t]<0 && int(y.people[r].size())>=y.beds[r])last=t-1;
            x.through[t]=last;
            // Adding a roommate cannot undo a noise or sleep conflict between
            // residents who both remain. Discount only recoverable losses.
            auto& row=y.people[r];
            scratch.clear();
            for(int h:row)if(h!=release[t]) {
                x.relief+=future(t,r,h);
                scratch.push_back(h);
            }
            row.swap(scratch);
            for(int i:row)if(y.unhappy[i]) {
                const auto& a=c.survey[i];
                int minimum=wishCost(t,i);
                if(a.companyType) {
                    bool found=false;
                    for(int j:row)if(i!=j && (a.companyType==1)==(y.dept[i]==y.dept[j]))found=true;
                    if(!found)minimum-=a.companyCost;
                }
                int prev=t?years[t-1].room[i]:previous[i];
                if(a.keep && prev>=0 && !y.beds[prev])minimum=max(0,minimum-a.keepCost);
                x.relief+=y.wish[i]-minimum;
                if(minimum==0 && unhappyYears[i]>1)x.relief+=unhappyW;
            }
            row.swap(scratch);
            if(release[t]>=0 && y.people[r].size()==1)x.relief+=sparePrice(y,r);
        }
        x.relief-=repairChange(x,{});
    }
    virtual bool canRelease(Stay s) const {
        return !local || s.lo>0 || previous[s.id]!=s.room;
    }

    void collect(int r) {
        int start=stays.size();
        bool vacant=false;
        for(int t=0;t<nYears;++t) {
            auto& y=years[t];
            if(int(y.people[r].size())<y.beds[r])vacant=true;
            for(int i:y.people[r]) {
                if(t && years[t-1].room[i]==r)continue;
                int end=t;
                while(end+1<nYears && years[end+1].room[i]==r)++end;
                bool fixed=false;
                for(int k=t;k<=end;++k)if(years[k].locked[i])fixed=true;
                Stay s{i,r,t,end};
                if(!fixed && canRelease(s))stays.push_back(s);
            }
        }
        Chain x;x.room=r;
        if(vacant && !local)groups.push_back(x);
        // A single long stay can trade with two back-to-back shorter stays.
        for(int j=start;j<int(stays.size());++j) {
            x.stays={j};
            groups.push_back(x);
            if(local)continue;
            for(int k=j+1;k<int(stays.size());++k)if(stays[k].lo==stays[j].hi+1) {
                x.stays={j,k};
                groups.push_back(x);
            }
        }
    }

    // Everything depending only on one resident and the destination can be
    // reused across all the different chains that contain the same stay.
    virtual int single(Stay s,int r) {
        int i=s.id,fee=0;
        if(c.students[i].access && !c.rooms[r].access)return INF;
        for(int t=s.lo;t<=s.hi;++t) {
            auto& y=years[t];
            // Opening another floor has a price, but leaving the old one may offset it.
            if(!y.floorCount[y.dept[i]][floor[r]])fee+=floorW;
            if(floor[s.room]!=floor[r] && y.floorCount[y.dept[i]][floor[s.room]]==1)fee-=floorW;
            fee-=personEdges(y,i,-1);
            y.room[i]=r;
            fee+=personEdges(y,i,-1);
            y.room[i]=s.room;
        }
        int a=s.lo?years[s.lo-1].room[i]:previous[i];
        int b=s.hi+1<nYears?years[s.hi+1].room[i]:-1;
        if(a==r || a==s.room || b==r || (b>=0 && years[s.hi+1].beds[r]!=years[s.hi+1].beds[s.room])) {
            auto path=itinerary(i);
            vector<int> old(nYears),now(nYears);
            fee-=itineraryCost(i,path,old);
            for(int t=s.lo;t<=s.hi;++t)path[t]=r;
            fee+=itineraryCost(i,path,now);
            for(int t=0;t<nYears;++t) {
                int gap=years[t].moves-years[t].budget;
                fee+=overloadW*(max(0,gap+now[t]-old[t])-max(0,gap));
            }
        }
        return fee;
    }

    // Estimate the room's full survey cost, including residents who stay.
    int roomCost(const Chain& in,const Chain& out) {
        int r=out.room,fee=0;
        bool vacancyChanged=false;
        for(int k:out.stays) {
            auto s=stays[k];
            for(int t=s.lo;t<=s.hi;++t)years[t].room[s.id]=in.room;
        }
        for(int t=0;t<nYears;++t) {
            auto& y=years[t];auto& row=y.people[r];
            int add=residentAt(in.stays,t);
            scratch.clear();
            for(int h:row)if(y.room[h]==r)scratch.push_back(h);
            if(add<0 && row.size()==scratch.size())continue;
            if(add>=0) {y.room[add]=r;scratch.push_back(add);}
            if(row.empty()!=scratch.empty()) {
                vacancyChanged=true;
                fee+=row.empty()?sparePrice(y,r):-sparePrice(y,r);
            }
            row.swap(scratch);
            for(int i:row) {
                bool unhappy;
                fee+=wishCost(t,i,&unhappy)-y.wish[i];
                int diff=int(unhappy)-int(y.unhappy[i]);
                // Last year's roster determines whether any old roommate
                // is kept after closure. All members of the new roster count.
                if(t+1<nYears && c.survey[i].keep && years[t+1].room[i]>=0 &&
                   (!years[t+1].beds[r] || (i==add && !years[t+1].beds[in.room]))) {
                    bool missed=false;
                    fee+=wishCost(t+1,i,&missed)-years[t+1].wish[i];
                    diff+=int(missed)-int(years[t+1].unhappy[i]);
                }
                if(!diff)continue;
                if(!delta[i])marked.push_back(i);
                int was=unhappyYears[i]+delta[i];
                fee+=unhappyW*(max(0,was+diff-1)-max(0,was-1));
                delta[i]+=diff;
            }
            row.swap(scratch);
            if(add>=0)y.room[add]=in.room;
        }
        if(vacancyChanged)fee+=repairChange(out,in.stays);
        for(int k:out.stays) {
            auto s=stays[k];
            for(int t=s.lo;t<=s.hi;++t)years[t].room[s.id]=r;
        }
        for(int i:marked)delta[i]=0;
        marked.clear();
        return fee;
    }
    // Chains occupy a single unbroken interval. Enumerate its compatible
    // destinations once per graph, preserving the original vertex order.
    struct Slot {int index,room,bound;};
    vector<vector<Slot>> options;
    vector<int> type;
    void indexSlots() {
        int empty=nYears*nYears;
        options.assign(empty+1,{});
        type.resize(groups.size());
        for(int k=0;k<int(groups.size());++k) {
            auto& y=groups[k];
            int t=y.stays.empty()?empty:stays[y.stays.front()].lo*nYears+stays[y.stays.back()].hi;
            type[k]=t;
            Slot slot{k,y.room,y.shift-y.relief};
            if(local) {
                options[t].push_back(slot);
                continue;
            }
            if(t!=empty)options[empty].push_back(slot);
            for(int a=0;a<nYears;++a)for(int b=a;b<=y.through[a];++b)
                options[a*nYears+b].push_back(slot);
        }
    }

    // First identify possible negative starts. Materialize the rest of a
    // vertex's outgoing arcs only if a path actually reaches it.
    // Earlier savings pay for the next link. Avoid building expensive
    // links until a path actually has enough credit to use them.
    void expandTo(int a,int bound) {
        if(limit[a]>=bound)return;
        auto& x=groups[a];
        auto& links=edges[a];links.clear();
        int prev=-1,base=0;
        for(auto v:options[type[a]]) {
            int r=v.room;
            if(r==x.room || used[r])continue;
            if(prev!=r) {
                base=-x.shift;
                for(int j:x.stays)base+=prices[j][roomIndex[r]];
                prev=r;
            }
            if(base+v.bound-x.refund>bound)continue;
            const auto& y=groups[v.index];
            int cost=base+y.shift+roomCost(x,y);
            if(cost<=bound)links.push_back({v.index,cost});
        }
        shuffle(links.begin(),links.end(),rng);
        sort(links.begin(),links.end(),[](Arc u,Arc v){return u.cost<v.cost;});
        limit[a]=bound;
    }

    void expand(int a,bool full) {
        expandTo(a,full?cutoff:-1);
    }
    virtual bool commit(const vector<Step>& moves) {
        // Peer links, floor activation and repeated dissatisfaction can
        // couple different arcs. Only the exact joint score decides.
        int cost=trySteps(moves,false);
        if(cost>0 || (cost==0 && (local || rng()%tieRate)))return false;
        trySteps(moves);
        if(cost<0)++wins;
        return true;
    }

    bool accept(const vector<int>& path) {
        ++tests;
        vector<Step> moves;
        int prev=path.back();
        for(int u:path) {
            for(int j:groups[prev].stays) {
                auto s=stays[j];
                for(int t=s.lo;t<=s.hi;++t)moves.push_back({t,s.id,-1,s.room,groups[u].room});
            }
            prev=u;
        }
        if(!commit(moves))return false;
        for(int h:path)used[groups[h].room]=true;
        return true;
    }

    // Single-transfer prices both assume that the other endpoint stays put.
    // Record earlier moves along this path, then correct each shared edge.
    struct Link {int oldRoom,newRoom,direction;};
    vector<Link> shared;
    vector<vector<int>> moved;

    int price(int r,int other,int direction) const {
        if(direction>0)return edge(r,other);
        if(direction<0)return edge(other,r);
        return peerW*((suite[r]!=suite[other])+(floor[r]!=floor[other])
            +(c.rooms[r].block!=c.rooms[other].block));
    }
    void markPath(const vector<int>& path,bool clear) {
        for(int j=1;j<int(path.size());++j)for(int k:groups[path[j-1]].stays) {
            auto s=stays[k];
            for(int t=s.lo;t<=s.hi;++t)moved[t][s.id]=clear?-1:groups[path[j]].room;
        }
    }
    int correctionBound(const vector<int>& path) {
        shared.clear();
        if(path.size()<2)return 0;
        markPath(path,false);
        int bound=0,r=groups[path.back()].room;
        for(int k:groups[path.back()].stays) {
            auto s=stays[k];
            for(int t=s.lo;t<=s.hi;++t) {
                auto& y=years[t];
                auto add=[&](int i,int dir) {
                    if(i<0 || moved[t][i]<0)return;
                    int a=y.room[i],b=moved[t][i];
                    shared.push_back({a,b,dir});
                    // A peer distance can fall by at most the distance moved.
                    bound+=(dir?orderW:price(a,b,0))+price(r,b,dir)-price(r,a,dir);
                };
                add(y.prevId[s.id],-1);
                add(y.nextId[s.id],1);
                for(int j:peers[s.id])add(j,0);
            }
        }
        markPath(path,true);
        return bound;
    }
    int correction(int a,int b) const {
        int total=0;
        for(auto p:shared) {
            int u=p.oldRoom,v=p.newRoom,d=p.direction;
            total+=price(b,v,d)-price(b,u,d)-price(a,v,d)+price(a,u,d);
        }
        return total;
    }

    // Start on a negative arc. A negative cycle can be rotated so that
    // every prefix has nonpositive cost. Keep one cheap path per vertex.
    // Room conflicts and the depth limit make this a heuristic.
    void scan(int root) {
        int n=groups.size();
        for(int v:queue){dist[v]=INF;queued[v]=false;}
        queue.clear();queue.push_back(root);
        dist[root]=0;path[root]={root};
        for(int p=0;p<int(queue.size()) && p<2*n;++p) {
            int v=queue[p];queued[v]=false;
            int discount=correctionBound(path[v]);
            if(v!=root) {
                // Savings on the prefix can pay for a costly return edge.
                // The usual expansion size is a cache hint, not a price cap.
                int credit=discount-dist[v],bound=max(credit,cutoff);
                if(staged && credit<orderW)bound=credit>0?orderW-1:0;
                expandTo(v,bound);
            }
            for(auto arc:edges[v]) {
                int u=arc.to,cost=dist[v]+arc.cost;
                if(cost>discount)break;
                cost+=correction(groups[v].room,groups[u].room);
                if(cost>0)continue;
                if(used[groups[u].room])continue;
                if(u==root) {
                    if(accept(path[v]))return;
                    continue;
                }
                if(cost>=dist[u] || int(path[v].size())>=maxDepth)continue;
                bool repeated=false;
                for(int j:path[v])if(groups[j].room==groups[u].room)repeated=true;
                if(repeated)continue;
                dist[u]=cost;
                path[u]=path[v];path[u].push_back(u);
                if(!queued[u])queue.push_back(u);
                queued[u]=true;
            }
        }
    }

    bool prepareGraph(const vector<int>& rooms) {
        groups.clear();stays.clear();
        for(int r:rooms)collect(r);
        int n=groups.size();
        if(n<2)return false;
        for(auto& x:groups)prepare(x);
        indexSlots();
        int nRooms=rooms.size();
        for(int k=0;k<nRooms;++k)roomIndex[rooms[k]]=k;
        prices.resize(stays.size());
        for(int j=0;j<int(stays.size());++j) {
            prices[j].resize(nRooms);
            for(int r:rooms)if(stays[j].room!=r)prices[j][roomIndex[r]]=single(stays[j],r);
        }
        limit.assign(n,-INF);edges.clear();edges.resize(n);
        dist.assign(n,INF);queued.assign(n,false);path.resize(n);queue.clear();
        return true;
    }

    void search(const vector<int>& rooms) {
        if(!prepareGraph(rooms))return;
        int n=groups.size();
        vector<int> roots;
        for(int i=0;i<n;++i) {
            expand(i,false);
            if(!edges[i].empty())roots.push_back(i);
        }
        shuffle(roots.begin(),roots.end(),rng);
        for(int s:roots)if(!used[groups[s].room])scan(s);
    }

    void initialize() {
        nYears=years.size();
        moved.assign(nYears,vector<int>(c.students.size(),-1));
        cutoff=max(2*orderW,max(offerW,2*peerW));
        delta.resize(c.students.size());roomIndex.resize(c.rooms.size());
        used.assign(c.rooms.size(),0);
    }

    void run(int passes) {
        initialize();
        // Small graphs resolve easy conflicts first. Revisit a floor only
        // while it improves. Then allow linked stays and cross-floor cycles.
        map<int, vector<int>> floors;
        for(int r=0;r<int(c.rooms.size());++r)floors[floor[r]].push_back(r);
        local=true;
        while(!floors.empty()) {
            for(auto it=floors.begin();it!=floors.end();) {
                const auto& rooms=it->second;
                int before=change;
                for(int r:rooms)used[r]=false;
                search(rooms);
                if(change==before)it=floors.erase(it);
                else ++it;
            }
        }
        local=false;
        for(int step=0;step<passes;++step) {
            used.assign(c.rooms.size(),0);
            for(const auto& rooms:blockRooms)search(rooms);
            cerr<<"round "<<step+1<<" cycles "<<tests<<" improved "<<wins<<" change "<<change<<'\n';
        }
    }
};
