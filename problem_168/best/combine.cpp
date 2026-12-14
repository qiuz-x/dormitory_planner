// Merge solutions obtained independently from the same fixed-building plan.
// A connected component contains complete student trajectories and all
// other changes touching the same (year, room), so capacities are preserved.
#include "../search/room_pairs/campus.h"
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
        for(auto& g:groups)if(trySteps(g.second,false)<0)trySteps(g.second);
        return saved-change;
    }
};

int main(int argc,char** argv) {
    if(argc<5) {
        cerr<<"usage: combine INPUT START OUTPUT OTHER [OTHER ...]"<<endl;
        return 1;
    }
    Json data,plan;
    ifstream(argv[1])>>data;
    ifstream(argv[2])>>plan;
    Campus campus(data);
    campus.readSurveys();
    Pool pool(campus,plan,0);
    long long original=pool.totalLoss();
    vector<vector<vector<int>>> donors;
    for(int k=4;k<argc;++k) {
        Json other;
        ifstream(argv[k])>>other;
        vector<vector<int>> paths;
        for(const auto& y:other.at("years"))paths.push_back(campus.readRooms(y.at("placements")));
        donors.push_back(paths);
    }
    int before;
    do {
        before=pool.change;
        for(int k=0;k<(int)donors.size();++k) {
            int gain=pool.merge(donors[k]);
            if(gain)cerr<<argv[k+4]<<" gain "<<gain<<endl;
        }
    } while(pool.change<before);
    pool.exportPlan(plan);
    RankingSearch check(campus,plan,0);
    long long score=check.totalLoss();
    cerr<<"original "<<original<<" combined "<<score<<endl;
    if(score!=original+pool.change || score>original)return 2;
    ofstream out(argv[3]);
    out<<plan.dump()<<'\n';
    return out?0:3;
}
