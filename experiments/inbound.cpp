#include "../problem_168/bed_cycles.h"

// Extend a chain at its receiving end. Every step chooses who can fill
// the bed just freed, so the available destination is known in advance.
struct Inbound: BedCycles {
    using BedCycles::BedCycles;
    struct Source {int u,lo,hi,bound;};
    vector<vector<Source>> inbound;
    vector<vector<vector<int>>> owner;
    vector<int> adjustment,touched;
    vector<char> seen;
    int attempts=0,ties=0;
    vector<Step> fallback;

    void index(const vector<int>& rooms) {
        inbound.assign(rooms.size(),{});
        int n=groups.size();
        adjustment.assign(n,0);seen.assign(n,0);
        touched.clear();
        for(int u=0;u<n;++u) {
            auto& x=groups[u];
            int a=-1,z=-1;
            for(int j:x.stays) {
                auto& s=stays[j];
                if(a<0)a=s.lo;
                z=s.hi;
                for(int t=s.lo;t<=s.hi;++t)owner[t][s.id].push_back(u);
            }
            for(int r:rooms)if(x.room!=r) {
                int id=roomIndex[r],cost=-x.shift-x.refund;
                for(int j:x.stays)cost+=prices[j][id];
                inbound[id].push_back({u,a,z,cost});
            }
        }
        for(auto& list:inbound)
            sort(list.begin(),list.end(),[](Source a,Source b){return a.bound<b.bound;});
    }
    void fill(int v,int bound) {
        if(limit[v]>=bound)return;
        auto& y=groups[v];
        auto& links=edges[v];links.clear();
        for(auto s:inbound[roomIndex[y.room]]) {
            if(s.bound+y.shift-y.relief>bound)break;
            auto& x=groups[s.u];
            if(used[x.room])continue;
            if(s.lo<0?y.stays.empty():y.through[s.lo]<s.hi)continue;
            int cost=s.bound+x.refund+y.shift+roomCost(x,y);
            if(cost<=bound)links.push_back({s.u,cost});
        }
        shuffle(links.begin(),links.end(),rng);
        sort(links.begin(),links.end(),[](Arc a,Arc b){return a.cost<b.cost;});
        limit[v]=bound;
    }
    // A link between two moved students was priced twice with the other
    // student still at home. Correct just the sources containing that link.
    int correct(const vector<int>& chain) {
        for(int u:touched) {seen[u]=0;adjustment[u]=0;}
        touched.clear();
        int dest=groups[chain.back()].room;
        for(int k=1;k<int(chain.size());++k) {
            auto& x=groups[chain[k]];
            int a=x.room,b=groups[chain[k-1]].room;
            for(int j:x.stays) {
                auto s=stays[j];
                for(int t=s.lo;t<=s.hi;++t) {
                    auto& y=years[t];
                    auto adjust=[&](int p,int dir) {
                        if(p<0 || y.room[p]<0 || c.rooms[y.room[p]].block!=c.rooms[dest].block || owner[t][p].empty())return;
                        int old=y.room[p];
                        int d=price(dest,b,dir)-price(dest,a,dir)-price(old,b,dir)+price(old,a,dir);
                        if(!d)return;
                        for(int u:owner[t][p]) {
                            if(!seen[u]) {seen[u]=1;touched.push_back(u);}
                            adjustment[u]+=d;
                        }
                    };
                    adjust(y.prevId[s.id],1);
                    adjust(y.nextId[s.id],-1);
                    for(int i:peers[s.id])adjust(i,0);
                }
            }
        }
        int saved=0;
        for(int u:touched)saved=max(saved,-adjustment[u]);
        return saved;
    }
    bool commit(const vector<Step>& steps) override {
        if(steps.empty())return false;
        int fee=trySteps(steps,false);
        if(fee<0) {trySteps(steps);++wins;return true;}
        if(!fee && (fallback.empty() || rng()%3==0))fallback=steps;
        return false;
    }
    void reverseScan(int root) {
        int n=groups.size();
        ++attempts;fallback.clear();
        for(int u:queue) {dist[u]=INF;queued[u]=0;}
        queue={root};path[root]={root};dist[root]=0;
        for(int k=0;k<int(queue.size()) && k<2*n;++k) {
            int v=queue[k];queued[v]=0;
            int credit=correct(path[v])-dist[v];
            if(v!=root)fill(v,credit<=0?0:credit<orderW?orderW-1:min(credit,cutoff));
            for(auto e:edges[v]) {
                int u=e.to;
                if(e.cost>credit)break;
                if(used[groups[u].room])continue;
                int cost=dist[v]+e.cost+adjustment[u];
                if(cost>0)continue;
                if(u==root) {
                    vector<int> f(path[v].rbegin(),path[v].rend());
                    if(accept(f))return;
                    continue;
                }
                if(cost>=dist[u] || int(path[v].size())>=maxDepth)continue;
                bool repeat=false;
                for(int h:path[v])if(groups[h].room==groups[u].room)repeat=true;
                if(repeat)continue;
                dist[u]=cost;path[u]=path[v];path[u].push_back(u);
                if(!queued[u])queue.push_back(u);
                queued[u]=1;
            }
        }
        if(!fallback.empty() && !trySteps(fallback)) {
            for(auto s:fallback)used[s.a]=used[s.b]=1;
            ++ties;
        }
    }
    void run(int rounds,int depth) {
        initialize();maxDepth=depth;
        owner.assign(nYears,vector<vector<int>>(c.students.size()));
        for(int k=0;k<rounds;++k) {
            used.assign(c.rooms.size(),0);
            for(auto& rooms:blockRooms) {
                if(!prepareGraph(rooms))continue;
                index(rooms);
                vector<int> roots;
                for(int i=0;i<int(groups.size());++i) {
                    fill(i,-1);
                    if(!edges[i].empty())roots.push_back(i);
                }
                shuffle(roots.begin(),roots.end(),rng);
                for(int r:roots)if(!used[groups[r].room])reverseScan(r);
                // Group numbers are local to this graph.
                for(auto& s:stays)for(int t=s.lo;t<=s.hi;++t)owner[t][s.id].clear();
            }
            cerr<<"starts "<<attempts<<" checks "<<tests<<" wins "<<wins<<" neutral "<<ties<<" change "<<change<<endl;
        }
    }
};
// inbound INPUT START OUTPUT seed rounds depth
int main(int argc,char** argv) {
    Json data,plan;ifstream(argv[1])>>data;ifstream(argv[2])>>plan;
    Campus c(data);c.readSurveys();
    Inbound s(c,plan,stoi(argv[4]));auto initial=s.totalLoss();
    s.run(stoi(argv[5]),stoi(argv[6]));s.finish(plan,initial);
    ofstream(argv[3])<<plan.dump()<<'\n';
    return 0;
}
