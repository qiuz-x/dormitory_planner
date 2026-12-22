#include "../problem_168/ranking_search.h"
#include <numeric>
#include "assignment.h"

// While a building reopens for a few years, a permutation of rooms
// keeps every roommate group and every move into and out of the building.
struct Shuffle : RankingSearch {
    using RankingSearch::RankingSearch;
    int rounds;
    vector<int> index;
    struct Match {
        int score=-matching::INF;
        vector<int> room;
    };
    Match arrange(const vector<int>& from,const vector<int>& to,int lo,int hi) {
        int n=max(from.size(),to.size()),m=to.size();
        vector<vector<int>> cost(n,vector<int>(n)),adj=cost,peer=cost;
        int live=0;
        for(int a=0;a<int(from.size());++a)index[from[a]]=a;
        for(int a=0;a<int(from.size());++a) {
            int r=from[a];
            bool access=false,fixed=false,used=false;
            for(int t=lo;t<=hi;++t) {
                auto& y=years[t];
                const auto& frozen=c.input.at("years").at(t).at("fixed");
                for(int i:y.people[r]) {
                    used=true;
                    if(c.students[i].access)access=true;
                    if(frozen.contains(c.students[i].id))fixed=true;
                    int j=y.nextId[i],q=y.offered[i];
                    if(q>=0 && floor[q]==floor[to[0]]) {
                        auto it=find(to.begin(),to.end(),q);
                        int k=it-to.begin();
                        cost[a][k]+=offerW;
                    }
                    if(j>=0 && floor[y.room[j]]==floor[r])adj[a][index[y.room[j]]]+=orderW;
                    for(int z:peers[i])if(y.room[z]>=0 && floor[y.room[z]]==floor[r])peer[a][index[y.room[z]]]+=peerW;
                }
            }
            if(!used)continue;
            ++live;
            for(int k=0;k<n;++k) {
                bool ok=k<m;
                if(ok) {
                    int q=to[k];
                    if((fixed && r!=q) || (access && !c.rooms[q].access))ok=false;
                    for(int t=lo;t<=hi;++t)
                        if(int(years[t].people[r].size())>years[t].beds[q])ok=false;
                }
                if(!ok)cost[a][k]=-matching::INF;
            }
        }
        Match best;
        if(live>m)return best;
        // Pad unequal floors with empty positions. Try interchanging any
        // two consecutive runs of rooms without reversing their order.
        vector<int> order(n);
        iota(order.begin(),order.end(),0);
        vector<int> bestOrder=order;
        auto evaluate=[&]() {
            int score=0;
            for(int k=0;k<n;++k) {
                int a=order[k];
                if(cost[a][k]<0)return;
                score+=cost[a][k];
                if(k && k<m) {
                    score+=adj[order[k-1]][a];
                    for(int p=k-1;p>=0 && suite[to[p]]==suite[to[k]];--p)
                        score+=peer[order[p]][a];
                }
            }
            if(score>best.score) {
                best.score=score;
                bestOrder=order;
            }
        };
        evaluate();
        for(int pass=0;pass<rounds && live;++pass) {
            int before=best.score;
            for(int a=0;a<n;++a)for(int b=a+1;b<n;++b)for(int d=b+1;d<=n;++d) {
                rotate(order.begin()+a,order.begin()+b,order.begin()+d);
                evaluate();
                rotate(order.begin()+a,order.begin()+a+d-b,order.begin()+d);
            }
            if(before==best.score)break;
            order=bestOrder;
        }
        best.room.assign(from.size(),-1);
        for(int k=0;k<m;++k)if(bestOrder[k]<int(from.size()))best.room[bestOrder[k]]=to[k];
        return best;
    }
    void solve(int b,int lo,int hi) {
        map<int,vector<int>> group;
        for(int r:blockRooms[b])group[floor[r]].push_back(r);
        vector<vector<int>> row;
        for(auto& p:group) {
            auto& v=p.second;
            sort(v.begin(),v.end(),[&](int a,int b){return c.rooms[a].position<c.rooms[b].position;});
            row.push_back(v);
        }
        int n=row.size();
        vector<vector<Match>> table(n,vector<Match>(n));
        vector<vector<int>> cost(n,vector<int>(n));
        for(int i=0;i<n;++i)for(int j=0;j<n;++j) {
            table[i][j]=arrange(row[i],row[j],lo,hi);
            cost[i][j]=-table[i][j].score;
        }
        auto target=matching::assignment(cost);
        vector<Step> steps;
        for(int i=0;i<n;++i) {
            int j=target[i];
            auto& dest=table[i][j].room;
            for(int a=0;a<int(row[i].size());++a) {
                int r=row[i][a],q=dest[a];
                if(r==q)continue;
                for(int t=lo;t<=hi;++t)for(int id:years[t].people[r])steps.push_back({t,id,-1,r,q});
            }
        }
        // Actual vacancies, maintenance and all years are priced together.
        int delta=trySteps(steps,false);
        if(delta<0)trySteps(steps);
        cerr<<c.blocks[b].id<<" "<<years[lo].year<<"-"<<years[hi].year<<" residents "<<steps.size()<<" delta "<<delta<<endl;
    }
    void run(string stop) {
        index.resize(c.rooms.size());
        for(int b=0;b<int(blockRooms.size());++b) {
            auto open=[&](int t) {
                for(int r:blockRooms[b])if(years[t].beds[r])return true;
                return false;
            };
            for(int t=1;t<int(years.size());++t)if(open(t) && !open(t-1)) {
                if(ifstream(stop))return;
                int hi=t;
                while(hi+1<int(years.size()) && open(hi+1))++hi;
                solve(b,t,hi);
            }
        }
    }
};
int main(int argc,char** argv) {
    Json data,plan;
    ifstream(argv[1])>>data;ifstream(argv[2])>>plan;
    Campus c(data);c.readSurveys();
    Shuffle s(c,plan,stoi(argv[4]));
    auto initial=s.totalLoss();
    s.rounds=stoi(argv[5]);
    s.run(argv[6]);
    s.finish(plan,initial);
    ofstream(argv[3])<<plan.dump()<<'\n';
}
