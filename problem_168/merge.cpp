// A building change must travel with the department's other changes.
// A connected component contains complete student trajectories and all
// other changes touching the same (year, room), so capacities are preserved.
#include "ranking_search.h"

struct Pool : RankingSearch {
    using RankingSearch::RankingSearch;
    int merge(const vector<vector<int>>& candidate) {
        int n=c.students.size();
        vector<int> parent(n);
        for(int i=0;i<n;++i)parent[i]=i;
        auto root=[&](int i) {
            while(i!=parent[i]) {
                parent[i]=parent[parent[i]];
                i=parent[i];
            }
            return i;
        };
        vector<Step> moves;
        for(int t=0;t<(int)years.size();++t) {
            vector<int> owner(c.rooms.size(),-1);
            for(int i=0;i<n;++i) {
                int from=years[t].room[i],to=candidate[t][i];
                if(from==to)continue;
                moves.push_back({t,i,-1,from,to});
                for(int r:{from,to}) {
                    if(owner[r]<0)owner[r]=i;
                    else parent[root(i)]=root(owner[r]);
                }
            }
        }
        map<int,vector<Step>> groups;
        for(auto step:moves)groups[root(step.i)].push_back(step);
        int saved=change;
        // Join all trajectories using the same building transition. This
        // preserves department assignments and vacancy counts by building.
        map<int,int> participant;
        for(auto& g:groups)for(auto step:g.second) {
            int a=c.rooms[step.a].block,b=c.rooms[step.b].block;
            if(a==b)continue;
            for(int k:{a,b}) {
                if(participant.count(k))parent[root(step.i)]=root(participant[k]);
                participant[k]=step.i;
            }
        }
        map<int,vector<Step>> migrations;
        for(auto& g:groups) {
            bool allowed=true;
            for(auto s:g.second)if(c.rooms[s.a].block!=c.rooms[s.b].block)allowed=false;
            if(!allowed) {
                auto& cluster=migrations[root(g.first)];
                cluster.insert(cluster.end(),g.second.begin(),g.second.end());
            }
            else if(trySteps(g.second,false)<0)trySteps(g.second);
        }
        for(auto& entry:migrations) {
            auto& migration=entry.second;
            int initial=change;
            long long old=totalLoss();
            if(trySteps(migration,true,true)<1000000) {
                long long delta=totalLoss()-old;
                if(delta<0)change=initial+delta;
                else {
                    reverse(migration.begin(),migration.end());
                    for(auto& step:migration)swap(step.a,step.b);
                    trySteps(migration,true,true);
                    if(change!=initial)throw runtime_error("rollback");
                }
            }
        }
        return saved-change;
    }
};

// With one candidate file, a common placement is a room name and a
// disagreement is a pair of room names. No student record is duplicated.
int main(int argc,char** argv) {
    if(argc<4) {
        cerr << "merge INPUT START OUTPUT [OTHER ...]\n";
        return 1;
    }
    Json data,plan;
    ifstream(argv[1]) >> data;
    ifstream(argv[2]) >> plan;
    Campus campus(data);
    campus.readSurveys();
    vector<vector<vector<int>>> donors;
    for(int k=4;k<max(argc,5);++k) {
        Json other;
        if(argc==4) {
            other=plan;
            int t=0;
            for(auto& y:plan["years"]) {
                auto& row=y["placements"];
                auto& alt=other["years"][t++]["placements"];
                for(auto it=row.begin();it!=row.end();++it) {
                    if(!it.value().is_array())continue;
                    auto choices=it.value();
                    it.value()=choices[0];
                    alt[it.key()]=choices[1];
                }
            }
        } else ifstream(argv[k]) >> other;
        vector<vector<int>> paths;
        for(const auto& y:other.at("years"))
            paths.push_back(campus.readRooms(y.at("placements")));
        donors.push_back(paths);
    }
    Pool pool(campus,plan,0);
    long long initial=pool.totalLoss();
    int before;
    do {
        before=pool.change;
        for(const auto& paths:donors)pool.merge(paths);
    } while(pool.change<before);
    pool.finish(plan,initial);
    ofstream out(argv[3]);
    out << plan.dump() << '\n';
    return out ? 0 : 1;
}
