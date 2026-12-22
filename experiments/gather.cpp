#include "../problem_168/ranking_search.h"

// In the final year, returning students have to move out of closed
// buildings anyway. Keep intake runs intact and move the others in pairs
// when at least one of them asked to keep a former roommate.
struct Gather : RankingSearch {
    using RankingSearch::RankingSearch;
    int pick(int n) {return rng()%n;}
    int t,block,drop,dept;
    vector<int> ids,focus,prior,dist;
    vector<vector<int>> choices,allowed;
    vector<char> movable;
    bool init(int b,int f,int d) {
        if(years.size()<2)return false;
        t=years.size()-1;
        block=b;drop=f;dept=d;
        auto& y=years[t];prior=years[t-1].room;
        ids.clear();focus.clear();
        choices.assign(y.floorCount.size(),{});
        allowed=y.floorCount;
        allowed[d][f]=0;
        movable.assign(c.students.size(),false);
        int free=0;
        for(int r:blockRooms[b])if(y.beds[r]) {
            for(int i:y.people[r]) {
                int a=prior[i];
                bool ok=a>=0 && y.beds[a]==0 && !y.locked[i];
                if(floor[r]==f && y.dept[i]==d) {
                    if(!ok)return false;
                    focus.push_back(i);
                }
                if(ok) {ids.push_back(i);movable[i]=true;}
            }
            bool used=false;
            for(int j=0;j<int(choices.size());++j)if(allowed[j][floor[r]]) {
                used=true;
                choices[j].push_back(r);
            }
            if(used)free+=y.beds[r]-int(y.people[r].size());
        }
        if(focus.empty() || choices[d].empty() || free<int(focus.size()))return false;
        // Cost of carrying one vacancy back to a floor where the target
        // department can use it, measured in department changes.
        int n=allowed[0].size();
        dist.assign(n,n);
        for(int r:choices[d])dist[floor[r]]=0;
        for(int j=0;j<int(choices.size());++j)for(const auto& row:choices) {
            int m=n;
            for(int r:row)m=min(m,dist[floor[r]]);
            for(int r:row)dist[floor[r]]=min(dist[floor[r]],m+1);
        }
        int beds=0;
        for(int r:blockRooms[b])if(dist[floor[r]]<n)
            beds+=y.beds[r]-int(y.people[r].size());
        return beds>=int(focus.size());
    }
    bool ok(int i,int r) {
        return movable[i] && allowed[years[t].dept[i]][floor[r]]
            && (!c.students[i].access || c.rooms[r].access);
    }
    int mate(int i,int a,int b) {
        if(!pick(8))return -1;
        for(int j:years[t].people[a])if(i!=j && prior[j]==prior[i] &&
           (c.survey[i].keep || c.survey[j].keep) && ok(j,b))return j;
        return -1;
    }
    void pack(int budget,const char* stop) {
        auto& y=years[t];
        vector<int> best;
        int low=0,n=focus.size(),tries=0;
        // The temporary penalty only guides the walk. Save a layout
        // when it removes this floor and lowers the original score.
        for(int step=0;step<budget;++step) {
            if(step%100000==0 && stop && ifstream(stop))break;
            double p=double(step)/budget;
            double temp=3.1*exp(-2.75*p);
            int i=n && !pick(3)?focus[pick(focus.size())]:ids[pick(ids.size())];
            int a=y.room[i],d=y.dept[i];
            if(choices[d].empty())continue;
            int b=choices[d][pick(choices[d].size())];
            if(a==b || !ok(i,b))continue;
            int m=mate(i,a,b),j=-1,k=-1;
            int incoming=1+(m>=0),free=y.beds[b]-int(y.people[b].size());
            if(free<incoming || (!y.people[b].empty() && !pick(2))) {
                if(y.people[b].empty())continue;
                j=y.people[b][pick(y.people[b].size())];
                if(!ok(j,a))continue;
                k=mate(j,b,a);
            }
            int net=incoming-(j>=0)-(k>=0);
            if(free<net || int(y.people[a].size())-net>y.beds[a])continue;
            int was=change;
            int left=y.floorCount[dept][drop];
            int ahead=dist[floor[a]]-dist[floor[b]];
            ++tries;
            edit(t,i,-1,b);
            if(m>=0)edit(t,m,-1,b);
            if(j>=0)edit(t,j,-1,a);
            if(k>=0)edit(t,k,-1,a);
            int now=y.floorCount[dept][drop];
            double diff=change-was;
            // A vacancy nearer to the destination is more useful.
            if(now<left)diff-=min(55.,10.+p*100.)*(left-now);
            if(left && now==left && dist[floor[a]]<int(dist.size()))diff+=ahead*net*5.0;
            if(diff>0 && rng()>rng.max()*exp(-diff/temp)) {
                if(k>=0)edit(t,k,-1,b);
                if(j>=0)edit(t,j,-1,b);
                if(m>=0)edit(t,m,-1,a);
                edit(t,i,-1,a);
            } else {
                n=now;
                if(!n && change<low) {best=y.room;low=change;}
            }
        }
        if(best.empty())return;
        for(int i:ids)if(y.room[i]!=best[i])edit(t,i,-1,best[i]);
        cerr<<c.blocks[block].id<<" residents "<<focus.size()
            <<" trials "<<tries<<" change "<<change<<endl;
    }
};
int main(int argc,char** argv) {
    Json input,plan;
    ifstream(argv[1])>>input;ifstream(argv[2])>>plan;
    Campus campus(input);campus.readSurveys();
    int seed=stoi(argv[4]),budget=stoi(argv[5]);
    Gather a(campus,plan,seed);
    auto base=a.totalLoss();
    int best=0;
    Json out=plan;
    const char* stop=argc>6?argv[6]:nullptr;
    for(int b=0;b<int(campus.blocks.size());++b) {
        auto& y=a.years.back();
        set<pair<int,int>> candidates;
        for(int r:a.blockRooms[b])for(int i:y.people[r])
            candidates.insert({a.floor[r],y.dept[i]});
        for(auto p:candidates) {
            if(stop && ifstream(stop))break;
            if(!a.init(b,p.first,p.second))continue;
            auto saved=y.room;
            a.pack(budget,stop);
            if(!y.floorCount[p.second][p.first] && a.change<best) {
                best=a.change;a.exportPlan(out);
            }
            for(int i:a.ids)if(y.room[i]!=saved[i])a.edit(a.t,i,-1,saved[i]);
            if(a.change)throw runtime_error("failed rollback");
        }
    }
    long long after=RankingSearch(campus,out,0).totalLoss();
    if(after!=base+best)throw runtime_error("score mismatch");
    cerr<<"penalty "<<base<<" -> "<<after<<endl;
    ofstream(argv[3])<<out.dump()<<'\n';
}
