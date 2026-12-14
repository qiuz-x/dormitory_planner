// Jointly interleave several intake runs over an entire sequence of rooms.
#include "../search/room_pairs/campus.h"
#include "ranking_search.h"
#include <chrono>
#include <unordered_map>

using Mask=unsigned long long;
const int INF=10000000;
Mask bit(int k) {return 1ULL<<k;}
int firstBit(Mask s) {return __builtin_ctzll(s);}
int countBits(Mask s) {return __builtin_popcountll(s);}

struct RunDP : RankingSearch {
    using RankingSearch::RankingSearch;
    struct Run {vector<int> ids;};
    struct RoomState {
        int room,lo,hi;
        Mask original=0;
        vector<int> free;
        vector<int> fee;
        unordered_map<Mask,int> price;
    };
    struct State {
        int cost;
        Mask parent;
    };
    vector<RoomState> doors;
    vector<Mask> runs;
    vector<int> ids,local,otherBad;
    vector<unordered_map<Mask,State>> layer;
    Mask all,hasNext;
    int t,h,n,limit,flex,pivot;
    vector<int> start,finish;
    vector<Mask> present;
    bool chosenStay(int k,int i) const {
        return local[i]>=0 && start[i]<=k && k<=finish[i];
    }
    int solved=0,improved=0,ties=0,truncated=0,largest=0;
    long long states=0,rosters=0;

    int lastYear(int k,int i) const {
        int r=years[k].room[i];
        while(k+1<(int)years.size() && years[k+1].room[i]==r)++k;
        return k;
    }
    int baseCost(int i,int r) const {
        if(c.students[i].access && !c.rooms[r].access)return INF;
        int cost=0;
        int t=start[i],h=finish[i];
        int p=years[t].prevId[i],q=years[t].nextId[i];
        if(p>=0 && !chosenStay(t,p))cost+=edge(years[t].room[p],r);
        if(q>=0 && !chosenStay(t,q))cost+=edge(r,years[t].room[q]);
        for(int k=t;k<=h;++k) {
            const auto& y=years[k];
            if(!y.floorCount[y.dept[i]][floor[r]])return INF;
            if(y.offered[i]>=0 && y.offered[i]!=r)cost+=offerW;
            for(int j:peers[i])if(y.room[j]>=0 && local[j]<0) {
                int a=y.room[j];
                cost+=peerW*((floor[a]!=floor[r])+(suite[a]!=suite[r])+(c.rooms[a].block!=c.rooms[r].block));
            }
        }
        if(c.students[i].first!=years[t].year || (h+1<(int)years.size() && years[h+1].room[i]>=0)) {
            auto path=itinerary(i);
            for(int k=t;k<=h;++k)path[k]=r;
            vector<int> moves(years.size());
            cost+=itineraryCost(i,path,moves);
        }
        return cost;
    }

    // Price simultaneous occupants, including unchanged roommates. Repeated
    // dissatisfaction counts unhappy years outside the current window too.
    int roster(RoomState& d,Mask chosen) {
        auto found=d.price.find(chosen);
        if(found!=d.price.end())return found->second;
        ++rosters;
        int r=d.room,fee=0;
        for(Mask b=chosen;b;b&=b-1) {
            int price=d.fee[firstBit(b)];
            if(price>=INF)return d.price[chosen]=INF;
            fee+=price;
        }
        for(int k=t;k<=h;++k)if(countBits(chosen & present[k])>d.free[k])
            return d.price[chosen]=INF;
        int original[4],members[4],size=0;
        for(Mask b=chosen;b;b&=b-1) {
            int i=ids[firstBit(b)];
            original[size]=years[pivot].room[i];members[size++]=i;
            for(int k=start[i];k<=finish[i];++k)years[k].room[i]=r;
        }
        // Every unchanged resident in this room has the same outside cost
        // in all candidates. Count their new bad years as they occur.
        vector<pair<int,int>> misses;
        for(int k=t;k<=h;++k) {
            auto& y=years[k];
            vector<int> previousRoster;
            previousRoster.swap(y.people[r]);
            for(int i:previousRoster)if(!chosenStay(k,i))y.people[r].push_back(i);
            for(int j=0;j<size;++j)if(chosenStay(k,members[j]))y.people[r].push_back(members[j]);
            for(int i:y.people[r]) {
                bool bad=false;
                fee+=wishCost(k,i,&bad);
                if(!bad)continue;
                int index=0;
                while(index<(int)misses.size() && misses[index].first!=i)++index;
                if(index==(int)misses.size())misses.push_back({i,otherBad[i]});
                if(misses[index].second++>0)fee+=unhappyW;
            }
            if(y.people[r].empty()!=previousRoster.empty()) {
                int b=c.rooms[r].block;
                if(y.beds[r]>=3 && previousRoster.empty() && y.ready[b]<=y.readyTarget[b])fee+=readyW;
                if(previousRoster.empty())for(int j:roomJobs[r]) {
                    const auto& job=jobs[j];
                    if(k<job.first || k>job.last || job.occupancy[k])continue;
                    int free=0;
                    for(int v=job.first;v<=job.last;++v)if(!job.occupancy[v])++free;
                    if(free==1)fee+=repairW;
                }
            }
            previousRoster.swap(y.people[r]);
        }
        for(int j=0;j<size;++j)for(int k=start[members[j]];k<=finish[members[j]];++k)years[k].room[members[j]]=original[j];
        return d.price[chosen]=fee;
    }

    // The low n bits are the consumed prefixes. The next bits identify
    // which runs supplied the previous room. Only the last consumed member
    // of each run can still connect to an unassigned successor.
    Mask previousEnds(Mask key) const {
        Mask result=0;
        for(Mask b=key>>n;b;b&=b-1) {
            Mask prefix=key & runs[firstBit(b)];
            result|=bit(63-__builtin_clzll(prefix));
        }
        return result;
    }
    int breaks(Mask chosen,Mask previousEnds) const {
        Mask need=(chosen>>1)&hasNext;
        return countBits(need & ~(chosen|previousEnds))*orderW;
    }
    int best,minimum,maximum;
    bool adjacent;
    Mask origin,placed,previousRoom;
    int prior;
    // Each possible roster consists of zero or more next IDs from each run.
    // Choosing from several runs in one room lets the sequences interleave.
    void extend(int a,int start,int size,Mask chosen,Mask touched) {
        if(size>=minimum) {
            int lower=prior+breaks(chosen,previousRoom);
            if(lower<=best) {
                int value=lower+roster(doors[a],chosen);
                if(value<=best) {
                    Mask key=placed|chosen;
                    if(adjacent)key|=touched<<n;
                    auto& dest=layer[a+1];
                    auto found=dest.find(key);
                    if(found==dest.end() || value<found->second.cost ||
                       (value==found->second.cost && rng()%2))dest[key]={value,origin};
                    if(a+1==(int)doors.size())best=min(best,value);
                }
            }
        }
        if(size==maximum)return;
        for(int j=start;j<(int)runs.size();++j) {
            Mask remaining=runs[j] & ~(placed|chosen);
            if(remaining)extend(a,j,size+1,chosen|(remaining&-remaining),touched|bit(j));
        }
    }
    vector<int> leftDoor,rightDoor;
    void mapDoors() {
        leftDoor.assign(c.rooms.size(),-1);rightDoor=leftDoor;
        for(const auto& rooms:blockRooms)for(int a:rooms)for(int b:rooms)
            if(a!=b && !edge(a,b)) {rightDoor[a]=b;leftDoor[b]=a;}
    }
    void prepareRooms() {
        doors.clear();
        map<pair<int,int>,int> order;
        for(int i:ids) {
            int r=years[pivot].room[i];
            order[{floor[r],c.rooms[r].position}]=r;
        }
        if(flex) {
            vector<int> extra;
            for(auto e:order) {
                int r=e.second;
                for(int a:{leftDoor[r],rightDoor[r]}) {
                    if(a<0)continue;
                    bool free=(int)years[pivot].people[a].size()<years[pivot].beds[a];
                    if(free)extra.push_back(a);
                }
            }
            for(int r:extra)order[{floor[r],c.rooms[r].position}]=r;
        }
        for(auto entry:order) {
            int r=entry.second;
            RoomState d;d.room=r;
            for(int i:years[pivot].people[r])if(local[i]>=0)d.original|=bit(local[i]);
            int size=countBits(d.original);
            d.lo=max(0,size-flex);d.hi=size+flex;
            d.free.resize(years.size());
            for(int k=t;k<=h;++k) {
                d.free[k]=years[k].beds[r]-int(years[k].people[r].size())+countBits(d.original&present[k]);
                if(k==pivot)d.hi=min(d.hi,d.free[k]);
                for(int i:years[k].people[r])otherBad[i]=unhappyYears[i];
            }
            for(int k=t;k<=h;++k)for(int i:years[k].people[r])if(years[k].unhappy[i])--otherBad[i];
            for(int i:ids)d.fee.push_back(baseCost(i,r));
            doors.push_back(std::move(d));
        }
    }
    // Charge an inevitable future break in the beam ranking as soon as
    // the predecessor can no longer be reached from the next room.
    int bound(Mask key) const {
        Mask used=key&all;
        Mask waiting=used & hasNext & ~(used>>1);
        return countBits(waiting & ~previousEnds(key))*orderW;
    }
    bool backward=false;
    bool connected(int a,int b) const {return backward?!edge(b,a):!edge(a,b);}
    void optimize() {
        int m=doors.size();
        if(m<2)return;
        ++solved;
        best=0;
        vector<int> lo(m+1),hi(m+1);
        for(int a=m-1;a>=0;--a) {
            auto& d=doors[a];
            lo[a]=lo[a+1]+d.lo;hi[a]=hi[a+1]+d.hi;
            Mask prev=0;
            if(a && connected(doors[a-1].room,d.room))prev=doors[a-1].original;
            best+=roster(d,d.original)+breaks(d.original,prev);
        }
        int initial=best;
        layer.clear();layer.resize(m+1);
        layer[0][0]={0,0};
        for(int a=0;a<m;++a) {
            adjacent=a+1<m && connected(doors[a].room,doors[a+1].room);
            auto& source=layer[a];
            if(source.empty())return;
            vector<pair<int,Mask>> keys;
            for(auto item:source) {
                int lower=item.second.cost+bound(item.first);
                if(lower<=best)keys.push_back({lower,item.first});
            }
            if((int)keys.size()>limit) {
                nth_element(keys.begin(),keys.begin()+limit,keys.end());
                keys.resize(limit);++truncated;
            }
            states+=keys.size();
            for(auto item:keys) {
                origin=item.second;prior=source.at(origin).cost;
                placed=origin&all;previousRoom=previousEnds(origin);
                int left=n-countBits(placed);
                minimum=max(doors[a].lo,left-hi[a+1]);
                maximum=min(doors[a].hi,left-lo[a+1]);
                if(minimum<=maximum)extend(a,0,0,0,0);
            }
        }
        if(!layer[m].count(all))return;
        Mask key=all;
        vector<Step> steps;
        for(int a=m-1;a>=0;--a) {
            Mask parent=layer[a+1].at(key).parent;
            Mask taken=(key & all) & ~parent;
            int r=doors[a].room;
            for(Mask b=taken;b;b&=b-1) {
                int i=ids[firstBit(b)],old=years[pivot].room[i];
                if(old!=r)for(int k=start[i];k<=finish[i];++k)steps.push_back({k,i,-1,old,r});
            }
            key=parent;
        }
        if(steps.empty())return;
        int delta=trySteps(steps,false);
        if(delta<0 || (delta==0 && best<=initial && rng()%2)) {
            trySteps(steps);
            if(delta<0) {++improved;largest=max(largest,-delta);}
            else ++ties;
        }
    }
    // Group stays by a year they have in common, irrespective of when
    // they started. A roommate may enter later and leave earlier.
    struct Window {int year;vector<Run> queues;};
    bool inspect(int k,int i) {
        int r=years[k].room[i],l=k;
        while(l>0 && years[l-1].room[i]==r)--l;
        if(l==0 && previous[i]==r)return false;
        start[i]=l;finish[i]=lastYear(k,i);
        for(int a=l;a<=finish[i];++a)if(years[a].locked[i])return false;
        return true;
    }
    vector<Window> windows(int width,int pass,int mode) {
        vector<Window> list;
        for(int k=0;k<(int)years.size();++k) {
            const auto& y=years[k];
            map<tuple<int,int,int>,vector<Run>> byFloor;
            for(int i=0;i<(int)c.students.size();++i) {
                int r=y.room[i];
                if(r<0 || !inspect(k,i))continue;
                int a=start[i];
                if(mode==0 && a!=k)continue;
                if(mode==1 && c.students[i].first!=years[a].year)continue;
                auto& seq=byFloor[{floor[r],a,years[a].dept[i]}];
                int p=years[a].prevId[i];
                if(seq.empty() || seq.back().ids.back()!=p || edge(y.room[p],r) ||
                   seq.back().ids.size()>=8 || (pass%2 && rng()%7==0))seq.push_back(Run());
                seq.back().ids.push_back(i);
            }
            map<int,vector<Run>> combined;
            for(auto& item:byFloor) {
                auto& q=combined[get<0>(item.first)];
                q.insert(q.end(),item.second.begin(),item.second.end());
            }
            for(auto& item:combined) {
                auto& seq=item.second;
                auto position=[&](const Run& a) {
                    return c.rooms[y.room[a.ids.front()]].position+c.rooms[y.room[a.ids.back()]].position;
                };
                stable_sort(seq.begin(),seq.end(),[&](const Run& a,const Run& b) {
                    return position(a)<position(b);
                });
                int step=max(1,width/2);
                for(int x=-int(rng()%step);x+1<(int)seq.size();x+=step) {
                    Window w;w.year=k;
                    int total=0;bool fresh=false;
                    for(int j=max(x,0);j<min(x+width,(int)seq.size());++j) {
                        if(total+(int)seq[j].ids.size()>56)break;
                        w.queues.push_back(seq[j]);total+=seq[j].ids.size();
                        for(int i:seq[j].ids)if(start[i]==k)fresh=true;
                    }
                    if(w.queues.size()<2 || !fresh)continue;
                    stable_sort(w.queues.begin(),w.queues.end(),[&](const Run& a,const Run& b) {
                        int i=a.ids.front(),j=b.ids.front();
                        return make_tuple(start[i],years[start[i]].dept[i],i)<
                               make_tuple(start[j],years[start[j]].dept[j],j);
                    });
                    list.push_back(w);
                }
            }
        }
        shuffle(list.begin(),list.end(),rng);
        return list;
    }
    void run(int width,int passes,int budget,int flexibility,int mode) {
        mapDoors();limit=budget;flex=flexibility;
        local.assign(c.students.size(),-1);
        otherBad.resize(c.students.size());
        start.resize(c.students.size());finish.resize(c.students.size());
        auto begin=chrono::steady_clock::now();
        for(int pass=0;pass<passes;++pass) {
            auto work=windows(width,pass,mode);
            for(auto& w:work) {
                pivot=t=h=w.year;
                ids.clear();runs.clear();hasNext=0;
                present.assign(years.size(),0);
                backward=(rng()%2)!=0;
                if(backward) {
                    reverse(w.queues.begin(),w.queues.end());
                    for(auto& seq:w.queues)reverse(seq.ids.begin(),seq.ids.end());
                }
                bool ok=true;
                for(auto& seq:w.queues) {
                    Mask mask=0;
                    for(int i:seq.ids) {
                        if(!inspect(pivot,i)) {ok=false;continue;}
                        int j=ids.size();
                        if(j && start[ids.back()]==start[i] &&
                           (backward?years[start[i]].prevId[ids.back()]:years[start[i]].nextId[ids.back()])==i)hasNext|=bit(j-1);
                        local[i]=j;ids.push_back(i);mask|=bit(j);
                        t=min(t,start[i]);h=max(h,finish[i]);
                        for(int k=start[i];k<=finish[i];++k)present[k]|=bit(j);
                    }
                    runs.push_back(mask);
                }
                if(ok) {
                    n=ids.size();all=bit(n)-1;
                    prepareRooms();
                    if(backward)reverse(doors.begin(),doors.end());
                    optimize();
                }
                for(int i:ids)local[i]=-1;
            }
            double secs=chrono::duration<double>(chrono::steady_clock::now()-begin).count();
            cerr<<"pass "<<pass+1<<" windows "<<solved<<" states "<<states<<" prunedLayers "<<truncated
                <<" rosters "<<rosters<<" improved "<<improved<<" ties "<<ties<<" largest "<<largest
                <<" change "<<change<<" sec "<<secs<<endl;
        }
    }
};

int main(int argc,char** argv) {
    if(argc<9) {
        cerr<<"usage: runs input start output seed queues passes states flexibility [mode]"<<endl;
        return 1;
    }
    int width=stoi(argv[5]);
    if(width<2 || width>8)return 1;
    Json data,plan;
    ifstream(argv[1])>>data;ifstream(argv[2])>>plan;
    Campus campus(data);campus.readSurveys();
    RunDP search(campus,plan,stoi(argv[4]));
    long long before=search.totalLoss();
    search.run(width,stoi(argv[6]),stoi(argv[7]),stoi(argv[8]),argc>9?stoi(argv[9]):0);
    search.exportPlan(plan);
    RankingSearch rebuilt(campus,plan,0);
    long long score=rebuilt.totalLoss();
    cerr<<"initial "<<before<<" rebuilt "<<score<<" incremental "<<before+search.change<<endl;
    if(score>before || score!=before+search.change)return 2;
    ofstream out(argv[3]);out<<plan.dump()<<'\n';
    return out?0:3;
}
