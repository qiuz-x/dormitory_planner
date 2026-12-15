#include "../problem_168/optimizer.h"
#include <tuple>

// Use an interval quota plan as the starting roster, then repair its conflicts.
struct Repack : Optimizer {
    using Optimizer::Optimizer;
    int last;
    struct Batch {
        int r,a,z,n;
        vector<int> ids;
    };
    struct Pack {vector<Batch> sources;vector<int> destinations;};
    vector<Pack> groups;
    vector<Step> moves() {
        vector<Step> v;
        for(auto& g:groups) {
            int k=0;
            for(auto& b:g.sources)for(int j=0;j<b.n;++j) {
                int r=g.destinations[k++];
                for(int t=b.a;t<=b.z;++t)v.push_back({t,b.ids[j],-1,b.r,r});
            }
        }
        return v;
    }
    vector<Step> match(const Json& recipe) {
        map<tuple<string,int,int>,Pack> trips;
        for(auto& e:recipe) {
            int r=c.roomId.at(e[0].get<string>()),a=e[1],z=e[2],n=e[4];
            string d=e[3];
            auto& g=trips[make_tuple(d,a,z)];
            if(n>0) {
                for(int j=0;j<n;++j)g.destinations.push_back(r);
                continue;
            }
            Batch batch{r,a,z,-n,{}};
            for(int i:years[a].people[r]) {
                if(c.students[i].access || (a?years[a-1].room[i]:previous[i])==r || (z<last && years[z+1].room[i]==r))continue;
                string dep=c.students[i].department;
                for(int t=0;t<=a;t++) {
                    auto& tr=c.input["years"][t]["transfers"];
                    auto& id=c.students[i].id;
                    if(tr.contains(id))dep=tr[id].get<string>();
                }
                if(dep!=d)continue;
                bool ok=true;
                for(int t=a;t<=z;++t)if(years[t].room[i]!=r || years[t].locked[i] || years[t].dept[i]!=years[a].dept[i])ok=false;
                if(ok)batch.ids.push_back(i);
            }
            if(int(batch.ids.size())<-n)throw runtime_error("selection");
            g.sources.push_back(batch);
        }
        groups.clear();
        for(auto& p:trips)groups.push_back(p.second);
        for(auto& g:groups) {
            shuffle(g.destinations.begin(),g.destinations.end(),rng);
            for(auto& s:g.sources)shuffle(s.ids.begin(),s.ids.end(),rng);
        }
        int current=trySteps(moves(),false);
        for(int iter=0;iter<90;++iter) {
            auto& g=groups[pick(groups.size())];
            auto& s=g.sources[pick(g.sources.size())];
            auto& v=pick(2)?g.destinations:s.ids;
            int i=pick(v.size()),j=pick(v.size());
            if(v[i]==v[j])continue;
            swap(v[i],v[j]);
            int val=trySteps(moves(),false);
            if(val<=current)current=val;
            else swap(v[i],v[j]);
        }
        return moves();
    }
    vector<vector<int>> starting;
    void tune(int b, vector<char>& seen,int width) {
        this->width=width;steps=790;strength=3;depth=7;
        auto& rooms=blockRooms[b];
        vector<Goal> tasks;
        for(int t=0;t<=last;++t)if(seen[t]) {
            auto& y=years[t];
            for(int r:rooms)for(int i:y.people[r]) {
                int j=y.nextId[i];
                if(y.wish[i]>starting[t][i])tasks.push_back({t,i,-3});
                if(j>=0 && edge(r,y.room[j]) && !pick(9))tasks.push_back({t,i,-2});
                if(y.offered[i]>=0 && y.offered[i]!=r && !pick(3))tasks.push_back({t,i,-1});
                for(int h:peers[i])if(i<h && y.room[h]>=0 && dist(r,y.room[h]) && !pick(5))
                    tasks.push_back({t,i,h});
            }
        }
        shuffle(tasks.begin(),tasks.end(),rng);
        vector<Step> saved;logbook.swap(saved);
        guided=true;
        for(auto g:tasks) {
            logbook.clear();
            auto& y=years[g.t];int i=g.i,r=y.room[i];
            if(g.j==-3) {
                if(y.wish[i]<=starting[g.t][i])continue;
                int start=change;
                int q=r;
                int company=c.survey[i].companyType;
                for(int k=0;k<40;++k) {
                    int a=rooms[pick(rooms.size())];
                    if(!y.beds[a])continue;
                    bool viable=false;
                    if(!y.locked[i] && y.floorCount[y.dept[i]][floor[a]]) {
                        for(int j:y.people[a])if(!company || (company==1)==(y.dept[i]==y.dept[j]))viable=true;
                    }
                    for(int j:y.people[a])if(y.floorCount[y.dept[j]][floor[r]] && (!company || (company==1)==(y.dept[i]==y.dept[j])))viable=true;
                    if(viable){q=a;break;}
                }
                priority=i;extra=3;
                region({g.t,i,q},width,steps,5);
                priority=-1;extra=0;
                if(change>start)settle(start);
            } else if(g.j==-2)fixOrder({g.t,i,y.nextId[i]});
            else {pairs=true;fix(g);}
            saved.insert(saved.end(),logbook.begin(),logbook.end());
        }
        guided=false;
        logbook.swap(saved);
    }
    void repair(int b,int before,int rounds,int width) {
        auto& rooms=blockRooms[b];
        int lastPoint=100000;
        vector<char> seen(years.size());
        for(auto s:logbook)seen[s.t]=1;
        for(int sweep=0;sweep<rounds;++sweep) {
            vector<Target> work;
            for(int t=0;t<=last;++t) {
                if(!seen[t])continue;
                auto& y=years[t];
                for(int r:rooms)for(int i:y.people[r]) {
                    int j=y.nextId[i];
                    if(j>=0 && edge(r,y.room[j]))work.push_back({t,i,-1});
                    int old=t?years[t-1].room[i]:previous[i];
                    if(y.locked[i] || (!t && r==old))continue;
                    if(t && c.survey[i].keep && old>=0 && !y.beds[old] && y.wish[i]) {
                        for(int h:years[t-1].people[old])if(h!=i && y.room[h]>=0 && y.room[h]!=r)
                            work.push_back({t,i,y.room[h]});
                    }
                    if(!peers[i].empty() && !pick(4)) {
                        for(int h:peers[i])if(h<i && y.room[h]>=0 && dist(r,y.room[h]))work.push_back({t,i,y.room[h]});
                    }
                    bool bad=y.wish[i] || (t<last && !years[t+1].beds[r] && c.survey[i].keep && years[t+1].wish[i]) || (y.offered[i]>=0 && y.offered[i]!=r);
                    if(!bad && pick(80))continue;
                    if(y.offered[i]>=0 && y.offered[i]!=r)work.push_back({t,i,y.offered[i]});
                    if(t && old==r && years[0].room[i]==r && previous[i]==r)continue;
                    int target=r;
                    for(int k=0;k<20;++k) {
                        int q=rooms[pick(rooms.size())];
                        if(!y.beds[q] || !y.floorCount[y.dept[i]][floor[q]])continue;
                        target=q;break;
                    }
                    work.push_back({t,i,target});
                }
            }
            shuffle(work.begin(),work.end(),rng);
            for(auto task:work)region(task,width-2+pick(5),sweep<8?460:960,4+int(sweep<4));
            if(sweep>6 && (sweep%2==1))tune(b,seen,width);
            if(sweep==1 || sweep==6 || sweep%15==14)cerr<<" "<<sweep+1<<"="<<change-before;
            if(sweep%12==11) {
                if(sweep>65 && change-before>25 && change-before>9*(lastPoint-change))break;
                lastPoint=change;
            }
        }
    }
    void run(const Json& list,int rounds,int width) {
        last=years.size()-1;
        init();track=lookAhead=true;cutoff=22;
        for(auto& recipe:list) {
            int start=change;
            starting.clear();for(auto& y:years)starting.push_back(y.wish);
            logbook=match(recipe);
            int b=c.rooms[logbook.front().a].block;

            int raw=trySteps(logbook,true,true);
            if(raw>=INF)continue;
            cerr<<c.blocks[b].id<<" raw "<<raw;
            repair(b,start,rounds,width);
            cerr<<" delta "<<change-start<<endl;
            if(change>=start) {
                undo(0);
                if(change!=start)throw runtime_error("rollback");
            }
            logbook.clear();
        }
    }
};

int main(int argc,char** argv) {
    if(argc<5) {
        cerr << "repack INPUT START OUTPUT QUOTAS [seed [rounds]]\n";
        return 1;
    }
    Json data,plan,quotas;
    ifstream(argv[1]) >> data;
    ifstream(argv[2]) >> plan;
    ifstream(argv[4]) >> quotas;
    Campus campus(data);
    campus.readSurveys();
    Repack solver(campus,plan,argc>5 ? stoi(argv[5]) : 1);
    long long initial=solver.totalLoss();
    solver.run(quotas,argc>6 ? stoi(argv[6]) : 180,11);
    solver.finish(plan,initial);
    ofstream out(argv[3]);
    out << plan.dump() << '\n';
    return out ? 0 : 1;
}
