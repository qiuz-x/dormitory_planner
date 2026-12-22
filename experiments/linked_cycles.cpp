#include "../problem_168/bed_cycles.h"

// For each student and possible destination find a cheap chain returning
// a bed to the student's original room. Join cycles along intake and peer links.
struct LinkedCycles : BedCycles {
    using BedCycles::BedCycles;
    struct Route {int cost;vector<Step> edits;};
    struct Plan {int cost;vector<int> routes;};
    vector<Route> actions;
    vector<Plan> choices;
    struct Offer {int room,route;};
    vector<vector<Offer>> options;
    vector<vector<int>> load;
    vector<int> active;
    vector<vector<Arc>> back;
    int ties=0;
    int depth,width;

    bool canRelease(Stay s) const override {
        return s.lo>0 || previous[s.id]!=s.room;
    }
    bool graph(const vector<int>& rooms) {
        if(!prepareGraph(rooms))return false;
        int n=groups.size();
        back.assign(n,{});
        for(int k=0;k<n;++k) {
            expand(k,true);
            for(auto e:edges[k])back[e.to].push_back({k,e.cost});
        }
        for(auto& a:back) {
            shuffle(a.begin(),a.end(),rng);
            sort(a.begin(),a.end(),[](Arc p,Arc q){return p.cost<q.cost;});
        }
        return true;
    }

    set<vector<int>> known;
    // The suffix is stored in reverse order, starting at the root.
    void addRoute(const vector<int>& path) {
        // A cycle can be reached from every participant. Give each
        // rotation the same identity before indexing anyone's options.
        auto key=path;
        rotate(key.begin(),min_element(key.begin(),key.end()),key.end());
        if(!known.insert(move(key)).second)return;
        int dest=groups[path.back()].room;
        vector<Step> edits;
        for(int u:path) {
            for(int k:groups[u].stays) {
                auto s=stays[k];
                for(int t=s.lo;t<=s.hi;++t)edits.push_back({t,s.id,-1,s.room,dest});
            }
            dest=groups[u].room;
        }
        int cost=trySteps(edits,false);
        if(cost>2*cutoff)return;
        int id=actions.size();
        if(cost<0)choices.push_back({cost,{id}});
        for(auto p:edits) {
            const auto& y=years[p.t];
            if(y.nextId[p.i]<0 && y.prevId[p.i]<0 && peers[p.i].empty())continue;
            int index=p.t*c.students.size()+p.i;
            if(options[index].empty())active.push_back(index);
            options[index].push_back({p.b,id});
        }
        actions.push_back({cost,move(edits)});
    }

    // Relax incoming arcs. Store the entire best suffix to prevent
    // using two different beds from the same source room in a cycle.
    struct Tail {int cost=INF;vector<int> path;};
    vector<Tail> tail;
    void returnBeds(int root) {
        vector<int> queue={root};
        tail[root].cost=0;tail[root].path={root};
        for(int k=0;k<int(queue.size());++k) {
            int v=queue[k];
            auto& p=tail[v];
            if(int(p.path.size())>=depth)continue;
            int count=0;
            for(auto e:back[v]) {
                if(v!=root && count++>=width)break;
                int j=e.to,cost=e.cost+p.cost;
                if(cost>cutoff)break;
                if(cost>=tail[j].cost)continue;
                bool skip=false;
                for(int h:p.path)if(groups[j].room==groups[h].room)skip=true;
                if(skip)continue;
                tail[j].cost=cost;tail[j].path=p.path;
                tail[j].path.push_back(j);
                queue.push_back(j);
            }
        }
        // A more expensive direct swap might leave someone free for a
        // second cycle. Keep it as well as the best route to each room.
        struct Goal {
            int cost=INF,via=-1;
            void offer(int value,int j) {
                if(value<cost) {cost=value;via=j;}
            }
        };
        int n=blockRooms[c.rooms[groups[root].room].block].size();
        vector<Goal> best(n),direct(n);
        vector<int> first(groups.size(),INF);
        for(auto e:edges[root]) {
            first[e.to]=e.cost;
            if(tail[e.to].cost==INF)continue;
            int r=roomIndex[groups[e.to].room];
            best[r].offer(e.cost+tail[e.to].cost,e.to);
        }
        for(auto e:back[root])if(first[e.to]!=INF) {
            int r=roomIndex[groups[e.to].room];
            direct[r].offer(e.cost+first[e.to],e.to);
        }
        for(int r=0;r<n;++r) {
            int j=best[r].via,k=direct[r].via;
            if(j>=0 && best[r].cost<=cutoff+orderW)addRoute(tail[j].path);
            if(k>=0 && direct[r].cost<=cutoff+orderW && (j!=k || tail[j].path.size()>2))
                addRoute({root,k});
        }
        for(int i:queue)tail[i].cost=INF;
    }

    // Single-chain prices counted shared links assuming the other
    // endpoint stood still. Replace both estimates by the joint price.
    int linkChange(int u,int v) {
        for(auto s:actions[u].edits)moved[s.t][s.i]=s.b;
        int cost=0;
        for(auto s:actions[v].edits) {
            if(moved[s.t][s.i]>=0){cost=INF;break;}
            const auto& y=years[s.t];
            auto fix=[&](int i,int direction) {
                if(i<0 || moved[s.t][i]<0)return;
                int a=y.room[i],b=moved[s.t][i];
                cost+=price(s.b,b,direction)-price(s.b,a,direction)
                     -price(s.a,b,direction)+price(s.a,a,direction);
            };
            fix(y.prevId[s.i],-1);fix(y.nextId[s.i],1);
            for(int i:peers[s.i])fix(i,0);
        }
        for(auto s:actions[u].edits)moved[s.t][s.i]=-1;
        return cost;
    }
    // A return cycle changes several stays. Index it at every endpoint,
    // retaining an alternative if the first route blocks a later change.
    void limitOptions() {
        for(int index:active) {
            auto& list=options[index];
            shuffle(list.begin(),list.end(),rng);
            sort(list.begin(),list.end(),[&](Offer a,Offer b) {
                if(a.room!=b.room)return a.room<b.room;
                auto& x=actions[a.route];auto& y=actions[b.route];
                if(x.cost!=y.cost)return x.cost<y.cost;
                return x.edits.size()<y.edits.size();
            });
            int pos=-1,count=0,n=0;
            for(auto u:list) {
                if(u.room!=pos){pos=u.room;count=0;}
                if(count>=2)continue;
                list[n++]=u;++count;
            }
            list.resize(n);
        }
    }
    // A graph vertex is a complete exchange. Join promising adjacent
    // exchanges into small groups without repeated resident-years.
    struct Link {int x,y,gain;};
    vector<Link> links;
    vector<int> right;
    void connect(int u,int v) {
        if(u==v)return;
        int solo=actions[u].cost+actions[v].cost;
        int cost=solo+linkChange(u,v);
        if(cost>=solo || cost>cutoff+orderW)return;
        if(cost<=0)choices.push_back({cost,{u,v}});
        // Prioritize large shared savings and a low joint cost.
        links.push_back({u,v,solo-2*cost});
    }

    void join(int t,int i) {
        auto& y=years[t];
        int offset=t*c.students.size();
        auto& src=options[offset+i];
        if(src.empty())return;
        if(y.nextId[i]>=0) {
            auto& other=options[offset+y.nextId[i]];
            for(auto a:src)for(int r:{a.room,right[a.room]})if(r>=0) {
                auto k=lower_bound(other.begin(),other.end(),r,[](Offer p,int r){return p.room<r;});
                while(k!=other.end() && k->room==r) {
                    connect(a.route,k->route);
                    ++k;
                }
            }
        }
        for(int j:peers[i])if(i<j && y.room[j]>=0) {
            int dist=price(y.room[i],y.room[j],0);
            for(auto a:src)for(auto b:options[offset+j]) {
                if(suite[a.room]==suite[b.room] || (dist>peerW && floor[a.room]==floor[b.room]))
                    connect(a.route,b.route);
            }
        }
    }

    void subsets(const vector<int>& ids) {
        int n=ids.size();
        if(n<3)return;
        // All interactions in this estimate have two endpoints. The price
        // of a subset follows by removing one cycle and adding its links.
        int best=0,chosen=0;
        vector<int> cost(1<<n);
        for(int i=0;i<n;++i) {
            vector<int> joint(i);
            for(int j=0;j<i;++j)joint[j]=linkChange(ids[j],ids[i]);
            for(int mask=0;mask<(1<<i);++mask) {
                int value=cost[mask]+actions[ids[i]].cost;
                int count=1;
                for(int j=0;j<i;++j)if(mask&(1<<j)) {
                    value+=joint[j];
                    ++count;
                }
                int next=mask|(1<<i);
                cost[next]=value;
                // Singles and pairs were considered during graph construction.
                if(count<3)continue;
                if(value<best || (value==best && (!chosen || rng()%2))) {
                    best=value;chosen=next;
                }
            }
        }
        if(chosen) {
            Plan p{best,{}};
            for(int k=0;k<n;++k)if(chosen&(1<<k))p.routes.push_back(ids[k]);
            choices.push_back(move(p));
        }
    }
    void clusters() {
        int n=actions.size();
        vector<int> id(n);
        vector<vector<int>> group(n);
        for(int i=0;i<n;++i) {
            id[i]=i;
            group[i].push_back(i);
        }
        shuffle(links.begin(),links.end(),rng);
        stable_sort(links.begin(),links.end(),[](Link a,Link b){return a.gain>b.gain;});
        for(auto e:links) {
            int x=id[e.x],y=id[e.y];
            if(x==y || group[x].size()+group[y].size()>10)continue;
            bool overlap=false;
            for(int j:group[x])for(auto a:actions[j].edits)moved[a.t][a.i]=1;
            for(int j:group[y])for(auto a:actions[j].edits)if(moved[a.t][a.i]>0)overlap=true;
            for(int j:group[x])for(auto a:actions[j].edits)moved[a.t][a.i]=-1;
            if(overlap)continue;
            for(int j:group[y]){id[j]=x;group[x].push_back(j);}
            group[y].clear();
        }
        for(auto& cluster:group)subsets(cluster);
    }
    // Recheck all capacities and the full objective for each chosen subset.
    void apply() {
        shuffle(choices.begin(),choices.end(),rng);
        stable_sort(choices.begin(),choices.end(),[](const Plan& a,const Plan& b){return a.cost<b.cost;});
        for(auto& p:choices) {
            vector<Step> edits;
            bool busy=false;
            for(int id:p.routes)for(auto s:actions[id].edits) {
                if(used[s.a] || used[s.b])busy=true;
                edits.push_back(s);
            }
            if(busy)continue;
            for(auto s:edits) {--load[s.t][s.a];++load[s.t][s.b];}
            for(auto s:edits) {
                auto& y=years[s.t];
                if(int(y.people[s.b].size())+load[s.t][s.b]>y.beds[s.b])busy=true;
            }
            for(auto s:edits)load[s.t][s.a]=load[s.t][s.b]=0;
            if(busy)continue;
            int cost=trySteps(edits,false);
            if(cost>0 || (!cost && rng()%6))continue;
            trySteps(edits);
            for(auto s:edits)used[s.a]=used[s.b]=true;
            if(cost<0)++wins;else ++ties;
        }
    }
    void solve(int length,int breadth) {
        initialize();depth=length;width=breadth;
        options.resize(nYears*c.students.size());
        right.assign(c.rooms.size(),-1);
        load.assign(nYears,vector<int>(c.rooms.size()));
        for(const auto& rooms:blockRooms) {
            for(int r:rooms)for(int q:rooms)
                if(floor[r]==floor[q] && c.rooms[q].position+1==c.rooms[r].position)right[q]=r;
            if(!graph(rooms))continue;
            tail.assign(groups.size(),{});
            actions.clear();choices.clear();known.clear();
            for(int k=0;k<int(groups.size());++k)if(groups[k].stays.size()==1) {
                auto s=stays[groups[k].stays[0]];
                auto& y=years[s.lo];
                if(y.nextId[s.id]>=0 || y.prevId[s.id]>=0 || !peers[s.id].empty())returnBeds(k);
            }
            limitOptions();
            links.clear();
            for(int t=0;t<nYears;++t)for(int r:rooms)for(int i:years[t].people[r])join(t,i);
            clusters();
            apply();
            for(int i:active)options[i].clear();
            active.clear();
        }
        cerr<<"improved "<<wins<<" ties "<<ties<<" delta "<<change<<'\n';
    }
};
int main(int argc,char** argv) {
    Json data,plan;
    ifstream(argv[1])>>data;ifstream(argv[2])>>plan;
    Campus c(data);c.readSurveys();
    LinkedCycles s(c,plan,stoi(argv[4]));
    auto base=s.totalLoss();
    s.solve(stoi(argv[5]),stoi(argv[6]));
    s.finish(plan,base);
    ofstream out(argv[3]);out<<plan.dump()<<'\n';
}
