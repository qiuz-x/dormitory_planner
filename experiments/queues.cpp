#include "../problem_168/optimizer.h"

// Visit a group of adjacent rooms in physical order. Each department can
// offer any prefix of its waiting list. Displaced residents join separate
// queues. Retain several alternative ways of dividing the remaining beds.
struct Queues: Optimizer {
    using Optimizer::Optimizer;
    struct Node {
        Mask used=0,pending=0;
        int cost=0,rank=0;
        unsigned char door[64]={};
    };
    map<pair<Mask,Mask>,int> index;
    vector<Node> cur,next;
    int at,need,widthLimit,n;
    Mask all,heads,required,continuation,arrows[64],preferred;

    // An internal relationship is charged just once, when its last
    // endpoint is placed. Other relationships are part of roomPrice.
    int inside(const Node& z,Mask add) {
        int delta=0;
        for(Mask v=add;v;v&=v-1) {
            int j=first(v);
            for(auto l:links[j]) {
                int a=j==l.a?l.b:l.a;
                if(add&bit(a))continue;
                if(!(z.used&bit(a)))continue;
                int r=doors[at].r,q=doors[z.door[a]].r;
                if(l.weight)delta+=l.weight*dist(r,q);
                else delta+=(stays[l.a].id==focus?1+extra:1)*(j==l.a?edge(r,q):edge(q,r));
            }
        }
        return delta;
    }
    void put(const Node& z,Mask add) {
        int fee=roomPrice(at,add);
        if(fee>=INF)return;
        int total=z.cost+fee+inside(z,add);
        Mask used=z.used|add,last=add&continuation;
        // Merge states that have seated the same residents and can
        // continue the same intake links at the next door.
        auto it=index.emplace(make_pair(used,last),int(next.size()));
        int id=it.first->second;
        if(it.second)next.push_back(z);
        else if(next[id].cost<total || (next[id].cost==total && pick(5)))return;
        Node& a=next[id];
        a=z;
        a.cost=total;a.used=used;
        for(Mask v=add;v;v&=v-1)a.pending^=arrows[first(v)];
        Mask unfixable=a.pending&~last;
        // A predecessor on a previous strip or a successor already seated
        // cannot form a directed pair with a person still in the queue.
        int loss=orderW*(pop(unfixable)+extra*bool(unfixable&preferred));
        a.rank=total+loss-peerW*pop(used);
        for(Mask v=add;v;v&=v-1)a.door[first(v)]=at;
    }
    // Seat a prefix from each queue, stopping at this year's capacity.
    // roomPrice also checks the capacity during every later year of a stay.
    void choose(const Node& z,Mask add,Mask candidates,int free) {
        if(!(required&~(z.used|add)) && pop(add)>=need)put(z,add);
        if(!free)return;
        while(candidates) {
            int i=first(candidates);candidates&=candidates-1;
            if(avoid[i]&add)continue;
            Mask more=bit(i+1)&~heads&doors[at].allowed&all;
            choose(z,add|bit(i),candidates|more,free-1);
        }
    }
    void solve(int t,int i,int j) {
        if(stays.size()<2 || doors.size()<2 || local[i]<0 || local[j]<0)return;
        ++clock;setup();
        n=stays.size();all=bit(n)-1;
        int m=doors.size();
        vector<Mask> future(m+1,0);
        vector<int> suffix(m+1,0);
        preferred=bit(local[i]);
        fill(arrows,arrows+n,0);
        for(int u=0;u<n;++u)if(later[u]>=0) {
            arrows[u]|=bit(u);arrows[later[u]]|=bit(u);
        }
        for(int a=m-1;a>=0;--a) {
            auto& d=doors[a];
            future[a]=future[a+1]|d.allowed;
            suffix[a]=suffix[a+1]+d.free[t];
        }
        cur.clear();cur.push_back(Node());
        for(at=0;at<m;++at) {
            auto& d=doors[at];
            next.clear();index.clear();
            continuation=0;
            if(at+1<m && !edge(d.r,doors[at+1].r))
                for(int b=0;b<n;++b)if(later[b]>=0 && (doors[at+1].allowed&bit(later[b])))continuation|=bit(b);
            required=all&~future[at+1];
            int capacity=d.free[t];
            for(auto& z:cur) {
                int remaining=n-pop(z.used);
                need=max(0,remaining-suffix[at+1]);
                if(need>capacity || pop(required&~z.used)>capacity)continue;
                Mask choices=(heads|(z.used<<1))&all&~z.used&d.allowed;
                choose(z,0,choices,capacity);
            }
            if(next.empty())return;
            if(int(next.size())>widthLimit) {
                nth_element(next.begin(),next.begin()+widthLimit,next.end(),
                    [](const Node& a,const Node& b){return a.rank<b.rank;});
                next.resize(widthLimit);
            }
            next.swap(cur);
        }
        // At the last door all residents have been placed, so only
        // one combined state remains. The true cost is checked in window.
        auto& z=cur.front();
        if(edge(doors[z.door[local[i]]].r,doors[z.door[local[j]]].r))return;
        for(int h=0;h<n;++h) {
            auto s=stays[h];
            int r=doors[z.door[h]].r;
            if(r!=s.home)for(int k=s.lo;k<=s.hi;++k)
                logbook.push_back({k,s.id,-1,s.home,r});
        }
    }

    void window(int t,int i,int j) {
        auto& y=years[t];
        int a=y.room[i],b=y.room[j];
        if(!edge(a,b) || c.rooms[a].block!=c.rooms[b].block)return;
        int size=min(62,width-1+pick(3));
        vector<int> rooms;
        auto addRoom=[&](int r){
            if(r>=0 && y.beds[r] && roomAt[r]<0 && int(rooms.size())<size) {
                roomAt[r]=0;rooms.push_back(r);
            }
        };
        addRoom(a);addRoom(b);addRoom(right[a]);addRoom(left[b]);
        int p=i,q=j;
        for(int z=0;z<size/2;++z) {
            if(p>=0)p=y.prevId[p];
            if(q>=0)q=y.nextId[q];
            if(p>=0)addRoom(y.room[p]);
            if(q>=0)addRoom(y.room[q]);
        }
        for(int k=0;k<int(rooms.size());++k) {
            addRoom(left[rooms[k]]);addRoom(right[rooms[k]]);
        }
        // Keep each physical strip in sequence but change the order of strips.
        vector<int> starts;
        for(int r:rooms)if(left[r]<0 || roomAt[left[r]]<0)starts.push_back(r);
        shuffle(starts.begin(),starts.end(),rng);
        if(pick(4)) {
            auto rank=[&](int start) {
                int first=INF;
                for(int x=start;x>=0 && roomAt[x]>=0;x=right[x])
                    for(int h:y.people[x])if(y.dept[h]==y.dept[i] && c.students[h].first==y.year)
                        first=min(first,h);
                return first;
            };
            stable_sort(starts.begin(),starts.end(),[&](int a,int b){return rank(a)<rank(b);});
        }
        doors.clear();stays.clear();lo=hi=t;
        map<int,vector<int>> queues;
        vector<int> free;
        for(int r:starts)for(int u=r;u>=0 && roomAt[u]>=0;u=right[u]) {
            roomAt[u]=doors.size();doors.emplace_back();doors.back().r=u;
            for(int h:y.people[u]) {
                if(y.prevId[h]>=0 || y.nextId[h]>=0)queues[y.dept[h]].push_back(h);
                else free.push_back(h);
            }
        }
        heads=0;
        for(auto& item:queues) {
            auto& ids=item.second;
            if(item.first==y.dept[i])sort(ids.begin(),ids.end());
            int last=-1;
            for(int h:ids) {
                if(last<0 || local[last]<0 || (y.prevId[h]!=last && (item.first==y.dept[i] || !pick(4))))heads|=bit(stays.size());
                add(t,h);last=h;
            }
        }
        if(!pick(6))shuffle(free.begin(),free.end(),rng);
        int stride=max(1,(int(free.size())+2)/3);
        for(int k=0;k<int(free.size());++k) {
            if(!(k%stride))heads|=bit(stays.size());
            add(t,free[k]);
        }
        logbook.clear();
        focus=i;extra=strength;
        solve(t,i,j);
        focus=-1;extra=0;
        for(int u:rooms)roomAt[u]=-1;
        for(auto s:stays)local[s.id]=-1;
        if(logbook.empty() || trySteps(logbook,false)>3*orderW)return;
        int initial=change;
        trySteps(logbook,true,true);
        if(change>initial)settle(initial);
    }
    void run(int rounds) {
        init();guided=lookAhead=cycles=true;
        for(int k=0;k<rounds;++k) {
            vector<Goal> goals;
            for(int t=0;t<int(years.size());++t) {
                auto& y=years[t];
                for(int i=0;i<int(y.room.size());++i) {
                    int j=y.nextId[i];
                    if(j>=0 && edge(y.room[i],y.room[j]))goals.push_back({t,i,j});
                }
            }
            shuffle(goals.begin(),goals.end(),rng);
            for(auto g:goals)window(g.t,g.i,g.j);
        }
    }
};
int main(int argc,char** argv) {
    Json data,plan;
    ifstream(argv[1])>>data;ifstream(argv[2])>>plan;
    Campus c(data);c.readSurveys();
    Queues s(c,plan,stoi(argv[4]));
    auto base=s.totalLoss();
    s.width=stoi(argv[5]);
    s.widthLimit=stoi(argv[6]);
    s.strength=3;s.steps=720;s.depth=9;
    s.run(stoi(argv[7]));
    s.finish(plan,base);
    ofstream out(argv[3]);out<<plan.dump()<<'\n';
}
