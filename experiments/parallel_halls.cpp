#include "../problem_168/corridor.h"

// Align two strips of rooms. A column can exchange any feasible subset of
// its residents. Dynamic programming connects the intake links between
// neighboring columns. The full score is checked before accepting a path.
struct ParallelHall : Corridor {
    using Corridor::Corridor;
    struct Choice {
        int value=0,price=0,last=-1;
        vector<Step> moves;
    };
    vector<vector<int>> moved;
    int radius,limit;
    // Keep the total enumeration bounded. Later stays can stay fixed.
    vector<Choice> column(int t,int a,int b) {
        vector<Choice> out(1);
        if(a==b || a<0 || b<0)return out;
        lo=hi=t;stays.clear();doors.clear();
        for(int r:{a,b}) {
            roomAt[r]=doors.size();doors.emplace_back();doors.back().r=r;
        }
        for(int d=0;d<int(years.size());++d) {
            if(stays.size()>11)break;
            for(int k:{t-d,t+d})if(k>=0 && k<int(years.size())) {
                for(int r:{a,b})for(int i:years[k].people[r])
                    if(stays.size()<15)add(k,i);
                if(!d)break;
            }
        }
        if(!stays.empty()) {
            ++clock;setup();
            Mask x=doors[0].people,y=doors[1].people;
            Mask candidates=(x&doors[1].allowed)|(y&doors[0].allowed);
            int old=roomPrice(0,x)+roomPrice(1,y);
            for(Mask v=candidates;v;v=(v-1)&candidates) {
                if(!(v&present[t]))continue;
                bool bad=false;
                for(Mask u=v;u;u&=u-1) {
                    int i=first(u);
                    Mask others=(x&bit(i)?y:x)^v;
                    if(avoid[i]&others) {bad=true;break;}
                }
                if(bad)continue;
                int cost=roomPrice(0,x^v);
                if(cost>=INF)continue;
                cost+=roomPrice(1,y^v);
                if(cost>=INF)continue;
                cost-=old+linkCost(v);
                exchange(0,1,v);cost+=linkCost(v);exchange(0,1,v);
                if(cost>5*orderW)continue;
                Choice z;
                for(Mask u=v;u;u&=u-1) {
                    Stay s=stays[first(u)];
                    for(int k=s.lo;k<=s.hi;++k)z.moves.push_back({k,s.id,-1,s.home,s.home==a?b:a});
                }
                z.price=trySteps(z.moves,false);
                if(z.price<=5*orderW)out.push_back(move(z));
            }
        }
        for(auto s:stays)local[s.id]=-1;
        roomAt[a]=roomAt[b]=-1;
        if(int(out.size())>limit) {
            shuffle(out.begin()+1,out.end(),rng);
            nth_element(out.begin()+1,out.begin()+limit,out.end(),[](const Choice& a,const Choice& b){return a.price<b.price;});
            out.resize(limit);
        }
        return out;
    }

    // For a link included in both separate prices, replace the two
    // one-sided changes by the simultaneous change.
    int correct(const Choice& z) {
        int d=0;
        for(auto s:z.moves) {
            int t=s.t;
            const auto& y=years[t];
            int a=y.prevId[s.i],b=y.nextId[s.i];
            if(a>=0 && moved[t][a]>=0) {
                int u=y.room[a],v=moved[t][a];
                d+=edge(v,s.b)+edge(u,s.a)-edge(v,s.a)-edge(u,s.b);
            }
            if(b>=0 && moved[t][b]>=0) {
                int u=y.room[b],v=moved[t][b];
                d+=edge(s.b,v)+edge(s.a,u)-edge(s.a,v)-edge(s.b,u);
            }
            for(int p:peers[s.i])if(moved[t][p]>=0) {
                int u=y.room[p],v=moved[t][p];
                d+=peerW*(dist(s.b,v)+dist(s.a,u)-dist(s.a,v)-dist(s.b,u));
            }
        }
        return d;
    }

    void solve(int t,int a,int b) {
        if(a==b || a<0 || b<0 || c.rooms[a].block!=c.rooms[b].block)return;
        // Clip the strips to prevent a room from participating twice.
        int before=radius,after=radius;
        if(floor[a]==floor[b]) {
            int cap=abs(c.rooms[a].position-c.rooms[b].position);
            if(cap<before+after+1) {before=pick(cap);after=cap-1-before;}
        }
        while(before-- && left[a]>=0 && left[b]>=0) {a=left[a];b=left[b];++after;}
        vector<vector<Choice>> dp(1,vector<Choice>(1));
        for(int k=0;k<=after && a>=0 && b>=0;++k,a=right[a],b=right[b]) {
            auto row=column(t,a,b);
            for(auto& v:row)v.value=INF;
            auto& prev=dp.back();
            for(int j=0;j<int(prev.size());++j) {
                auto& u=prev[j];
                for(auto s:u.moves)moved[s.t][s.i]=s.b;
                for(auto& v:row) {
                    int cost=u.value+v.price+(j?correct(v):0);
                    if(cost<v.value || (cost==v.value && pick(2))) {
                        v.last=j;v.value=cost;
                    }
                }
                for(auto s:u.moves)moved[s.t][s.i]=-1;
            }
            dp.push_back(move(row));
        }
        int best=0;
        vector<Step> saved;
        for(int k=1;k<int(dp.size());++k)for(int j=1;j<int(dp[k].size());++j) {
            if(dp[k][j].value>0)continue;
            int p=j;
            vector<Step> path;
            for(int d=k;d>=1;--d) {
                auto& v=dp[d][p];p=v.last;
                path.insert(path.end(),v.moves.begin(),v.moves.end());
            }
            int price=trySteps(path,false);
            if(price<best || (price==best && (saved.empty() || pick(2)))) {
                best=price;saved.swap(path);
            }
        }
        if(!saved.empty())trySteps(saved);
    }
    void run(int rounds) {
        init();cycles=lookAhead=true;
        moved.assign(years.size(),vector<int>(c.students.size(),-1));
        struct Task {int t,i,j;};
        for(int pass=0;pass<rounds;++pass) {
            vector<Task> tasks;
            for(int t=0;t<int(years.size());++t) {
                auto& y=years[t];
                for(int i=0;i<int(y.room.size());++i) {
                    int j=y.nextId[i];
                    if(j>=0 && edge(y.room[i],y.room[j]))tasks.push_back({t,i,j});
                    if(y.room[i]<0)continue;
                    for(int p:peers[i])if(p>i && y.room[p]>=0 && dist(y.room[i],y.room[p]))
                        if(!t || years[t-1].room[i]!=y.room[i] || years[t-1].room[p]!=y.room[p])tasks.push_back({t,i,p});
                }
            }
            shuffle(tasks.begin(),tasks.end(),rng);
            for(auto p:tasks) {
                auto& y=years[p.t];int a=y.room[p.i],b=y.room[p.j];
                if(y.nextId[p.i]!=p.j || pick(3)==0)solve(p.t,a,b);
                else if(pick(2) && right[a]>=0)solve(p.t,right[a],b);
                else solve(p.t,a,left[b]);
            }
        }
    }
};
int main(int argc,char** argv) {
    Json data,plan;
    ifstream(argv[1])>>data;ifstream(argv[2])>>plan;
    Campus c(data);c.readSurveys();
    ParallelHall s(c,plan,stoi(argv[4]));
    s.radius=argc>5?stoi(argv[5]):6;
    s.limit=argc>6?stoi(argv[6]):24;
    auto initial=s.totalLoss();
    s.run(argc>7?stoi(argv[7]):1);
    s.finish(plan,initial);
    ofstream out(argv[3]);out<<plan.dump()<<'\n';
}
