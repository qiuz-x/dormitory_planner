#include "../room_pairs/ranking_search.h"

struct PacketSearch : RankingSearch {
    using RankingSearch::RankingSearch;
    vector<int> match(const vector<vector<int>>& cost) const {
        int n=cost.size();
        vector<int> u(n+1),v(n+1),owner(n+1),via(n+1);
        for(int row=1;row<=n;++row) {
            owner[0]=row;
            vector<int> dist(n+1,100000000);
            vector<bool> used(n+1);
            int col=0;
            do {
                used[col]=true;
                int i=owner[col], delta=100000000, next=0;
                for(int j=1;j<=n;++j) if(!used[j]) {
                    int d=cost[i-1][j-1]-u[i]-v[j];
                    if(d<dist[j]) {dist[j]=d; via[j]=col;}
                    if(dist[j]<delta) {delta=dist[j]; next=j;}
                }
                for(int j=0;j<=n;++j) {
                    if(used[j]) {u[owner[j]]+=delta; v[j]-=delta;}
                    else dist[j]-=delta;
                }
                col=next;
            } while(owner[col]);
            while(col) {int last=via[col]; owner[col]=owner[last]; col=last;}
        }
        vector<int> result(n);
        for(int j=1;j<=n;++j) result[owner[j]-1]=j-1;
        return result;
    }
    struct Packet {int room;vector<int> members;};
    int batches=0,accepted=0;
    int price(const Packet& from,const Packet& slot,int l,int u) {
        int dest=slot.room,fee=0;
        for(int i:from.members) {
            if(c.students[i].access && !c.rooms[dest].access)return 1000000;
            auto path=itinerary(i);vector<int> before(years.size()),after(years.size());
            int old=itineraryCost(i,path,before);
            for(int t=l;t<=u;++t)path[t]=dest;
            int cost=itineraryCost(i,path,after);if(cost>=1000000)return 1000000;
            fee+=cost-old;
            for(int t=l;t<=min((int)years.size()-1,u+1);++t) {
                int x=years[t].moves-years[t].budget;
                fee+=overloadW*(max(0,x+after[t]-before[t])-max(0,x));
            }
        }
        vector<vector<int>> saved;map<int,int> annualBad;
        for(int t=l;t<=u;++t) {
            auto& y=years[t];auto& people=y.people[dest];saved.push_back(people);
            for(int j:slot.members)people.erase(find(people.begin(),people.end(),j));
            for(int i:from.members){people.push_back(i);y.room[i]=dest;}
        }
        for(int t=l;t<=u;++t) {
            auto& y=years[t];
            for(int i:y.people[dest]){
                bool miss=false;fee+=wishCost(t,i,&miss);annualBad[i]+=int(miss)-int(y.unhappy[i]);
            }
            for(int i:from.members)fee+=personEdges(y,i,-1);
            if(floor[from.room]!=floor[dest]){
                map<int,int> moved;
                for(int i:from.members)++moved[y.dept[i]];
                for(auto e:moved) {
                    const auto& ct=y.floorCount[e.first];
                    if(!ct[floor[dest]])fee+=floorW;
                    if(ct[floor[from.room]]==e.second)fee-=floorW;
                }
            }
        }
        for(auto e:annualBad)fee+=unhappyW*(max(0,unhappyYears[e.first]+e.second-1)-max(0,unhappyYears[e.first]-1));
        for(int t=l;t<=u;++t){
            years[t].people[dest]=saved[t-l];
            for(int i:from.members)years[t].room[i]=from.room;
        }
        return fee;
    }
    void matchPackets(const vector<Packet>& group,int l,int u) {
        int n=group.size();if(n<2)return;++batches;
        vector<vector<int>> cost(n,vector<int>(n));
        for(int i=0;i<n;++i)for(int j=0;j<n;++j)cost[i][j]=price(group[i],group[j],l,u);
        auto next=match(cost);vector<char> visited(n);
        vector<vector<Step>> cycles;vector<Step> joined;
        for(int k=0;k<n;++k)if(!visited[k] && next[k]!=k) {
            vector<Step> steps;
            for(int i=k;!visited[i];i=next[i]) {
                visited[i]=true;
                for(int j:group[i].members)for(int t=l;t<=u;++t)
                    steps.push_back({t,j,-1,group[i].room,group[next[i]].room});
            }
            cycles.push_back(steps);joined.insert(joined.end(),steps.begin(),steps.end());
        }
        int combined=trySteps(joined,false),separate=0;
        for(const auto& steps:cycles)separate+=min(0,trySteps(steps,false));
        if(combined<0 && combined<=separate){trySteps(joined);++accepted;return;}
        for(const auto& steps:cycles)if(trySteps(steps,false)<0){trySteps(steps);++accepted;}
    }
    void run(Json& plan,int passes) {
        int h=years.size();
        for(int pass=0;pass<passes;++pass) {
            for(int len=h;len>=1;--len)for(int l=0;l+len<=h;++l) {
                int u=l+len-1;
                for(const auto& rooms:blockRooms)for(int size=1;size<=3;++size) {
                    vector<Packet> packets;
                    for(int r:rooms) {
                        vector<pair<int,int>> ranked;
                        for(int i:years[l].people[r]){
                            bool fits=true;int wish=0;
                            for(int t=l;t<=u;++t) {
                                auto& y=years[t];fits &= y.room[i]==r && !y.locked[i];
                                wish+=y.wish[i]+(y.unhappy[i] && unhappyYears[i]>1)*unhappyW;
                            }
                            if(!fits)continue;
                            int prev=l?years[l-1].room[i]:previous[i];
                            int future=u+1<h?years[u+1].room[i]:-1;
                            int priority=(prev!=r && future!=r)*openW;
                            if(pass%3==0)priority+=wish;
                            if(pass%3==1)priority+=int(rng()%(openW+1));
                            if(pass%3==2)priority=wish+int(rng()%(openW+1));
                            ranked.push_back({priority,i});
                        }
                        if((int)ranked.size()<size)continue;
                        shuffle(ranked.begin(),ranked.end(),rng);
                        stable_sort(ranked.begin(),ranked.end(),[](pair<int,int> x,pair<int,int> y){return x.first>y.first;});
                        Packet p={r,{}};for(int k=0;k<size;++k)p.members.push_back(ranked[k].second);
                        packets.push_back(p);
                    }
                    shuffle(packets.begin(),packets.end(),rng);
                    if(pass%2==0)stable_sort(packets.begin(),packets.end(),[&](const Packet& x,const Packet& y){return floor[x.room]<floor[y.room];});
                    for(int j=0;j<(int)packets.size();j+=32) {
                        int end=min(j+32,(int)packets.size());vector<Packet> group(packets.begin()+j,packets.begin()+end);
                        matchPackets(group,l,u);
                    }
                }
            }
            cerr<<"Packet pass="<<pass+1<<" assignments="<<batches<<" accepted="<<accepted<<" delta="<<change<<"\n";
        }
        exportPlan(plan);
    }
};
