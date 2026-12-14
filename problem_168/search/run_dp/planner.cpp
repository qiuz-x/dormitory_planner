// Jointly interleave several intake runs over an entire sequence of rooms.
#include "../room_pairs/campus.h"
#include "../../best/ranking_search.h"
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
    int t,h,n,limit,flex;
    int solved=0,improved=0,ties=0,truncated=0,largest=0;
    long long states=0,rosters=0;

    int lastYear(int k,int i) const {
        int r=years[k].room[i];
        while(k+1<(int)years.size() && years[k+1].room[i]==r)++k;
        return k;
    }
    bool available(int i) const {
        for(int k=t;k<=h;++k)
            if(years[k].locked[i] || years[k].dept[i]!=years[t].dept[i])return false;
        return true;
    }
    int baseCost(int i,int r) const {
        if(c.students[i].access && !c.rooms[r].access)return INF;
        int cost=0;
        int p=years[t].prevId[i],q=years[t].nextId[i];
        if(p>=0 && local[p]<0)cost+=edge(years[t].room[p],r);
        if(q>=0 && local[q]<0)cost+=edge(r,years[t].room[q]);
        for(int k=t;k<=h;++k) {
            const auto& y=years[k];
            if(!y.floorCount[y.dept[i]][floor[r]])return INF;
            if(y.offered[i]>=0 && y.offered[i]!=r)cost+=offerW;
            for(int j:peers[i])if(y.room[j]>=0 && local[j]<0) {
                int a=y.room[j];
                cost+=peerW*((floor[a]!=floor[r])+(suite[a]!=suite[r])+(c.rooms[a].block!=c.rooms[r].block));
            }
        }
        if(h+1<(int)years.size() && years[h+1].room[i]>=0) {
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
        int original[4],members[4],size=0;
        for(Mask b=chosen;b;b&=b-1) {
            int i=ids[firstBit(b)];
            original[size]=years[t].room[i];members[size++]=i;
            for(int k=t;k<=h;++k)years[k].room[i]=r;
        }
        // Every unchanged resident in this room has the same outside cost
        // in all candidates. Count their new bad years as they occur.
        vector<pair<int,int>> misses;
        for(int k=t;k<=h;++k) {
            auto& y=years[k];
            vector<int> previousRoster;
            previousRoster.swap(y.people[r]);
            for(int i:previousRoster)if(local[i]<0)y.people[r].push_back(i);
            for(int j=0;j<size;++j)y.people[r].push_back(members[j]);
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
        for(int j=0;j<size;++j)for(int k=t;k<=h;++k)years[k].room[members[j]]=original[j];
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
                    if(found==dest.end() || value<found->second.cost)dest[key]={value,origin};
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
            int r=years[t].room[i];
            order[{floor[r],c.rooms[r].position}]=r;
        }
        if(flex) {
            vector<int> extra;
            for(auto e:order) {
                int r=e.second;
                for(int a:{leftDoor[r],rightDoor[r]}) {
                    if(a<0)continue;
                    bool free=true;
                    for(int k=t;k<=h;++k)
                        if((int)years[k].people[a].size()>=years[k].beds[a])free=false;
                    if(free)extra.push_back(a);
                }
            }
            for(int r:extra)order[{floor[r],c.rooms[r].position}]=r;
        }
        for(auto entry:order) {
            int r=entry.second;
            RoomState d;d.room=r;
            for(int i:years[t].people[r])if(local[i]>=0)d.original|=bit(local[i]);
            int size=countBits(d.original);
            d.lo=max(0,size-flex);d.hi=size+flex;
            for(int k=t;k<=h;++k) {
                int free=years[k].beds[r]-int(years[k].people[r].size());
                d.hi=min(d.hi,size+free);
                for(int i:years[k].people[r])otherBad[i]=unhappyYears[i];
            }
            for(int k=t;k<=h;++k)for(int i:years[k].people[r])if(years[k].unhappy[i])--otherBad[i];
            for(int i:ids)d.fee.push_back(baseCost(i,r));
            doors.push_back(std::move(d));
        }
    }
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
            if(a && !edge(doors[a-1].room,d.room))prev=doors[a-1].original;
            best+=roster(d,d.original)+breaks(d.original,prev);
        }
        int initial=best;
        layer.clear();layer.resize(m+1);
        layer[0][0]={0,0};
        for(int a=0;a<m;++a) {
            adjacent=a+1<m && !edge(doors[a].room,doors[a+1].room);
            auto& source=layer[a];
            if(source.empty())return;
            vector<pair<int,Mask>> keys;
            for(auto item:source)keys.push_back({item.second.cost,item.first});
            if((int)keys.size()>limit) {
                nth_element(keys.begin(),keys.begin()+limit,keys.end());
                keys.resize(limit);++truncated;
            }
            states+=keys.size();
            for(auto item:keys) {
                prior=item.first;origin=item.second;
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
                int i=ids[firstBit(b)],old=years[t].room[i];
                if(old!=r)for(int k=t;k<=h;++k)steps.push_back({k,i,-1,old,r});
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

    struct Window {int first,last; vector<Run> queues;};
    vector<Window> windows(int width,int pass) {
        vector<Window> list;
        for(t=0;t<(int)years.size();++t) {
            auto& y=years[t];
            for(int i=0;i<(int)c.students.size();++i) {
                if(y.prevId[i]>=0 || y.nextId[i]<0)continue;
                map<pair<int,int>,vector<Run>> byEnd;
                for(int j=i;j>=0;j=y.nextId[j]) {
                    int r=y.room[j];
                    h=lastYear(t,j);
                    if(!available(j))continue;
                    auto& runs=byEnd[{h,c.rooms[r].block}];
                    int p=y.prevId[j];
                    if(runs.empty() || runs.back().ids.back()!=p || edge(y.room[p],r) || runs.back().ids.size()>=12)
                        runs.push_back(Run());
                    runs.back().ids.push_back(j);
                }
                for(auto& entry:byEnd) {
                    auto& seq=entry.second;
                    int size=seq.size();
                    if(size<2)continue;
                    int start=0;
                    while(start+1<size) {
                        int end=min(start+width,size);
                        if(!start && pass && size>width)end-=rng()%(width-1);
                        Window w;w.first=t;w.last=entry.first.first;
                        int cnt=0;
                        for(int a=start;a<end;++a) {
                            if(cnt+(int)seq[a].ids.size()>56)break;
                            w.queues.push_back(seq[a]);
                            cnt+=seq[a].ids.size();
                        }
                        if(w.queues.size()>=2)list.push_back(w);
                        start+=max(1,int(w.queues.size())-1);
                    }
                }
            }
        }
        shuffle(list.begin(),list.end(),rng);
        return list;
    }
    // A spatial window releases multiple departments at once. Collect
    // residents in corridor order, then group each intake into ordered
    // subsequences. Within one room all tied occupants are interchangeable
    // as far as check-in order is concerned.
    vector<Window> spatial(int width,int pass) {
        vector<Window> list;
        for(t=0;t<(int)years.size();++t) {
            const auto& y=years[t];
            map<pair<int,int>,vector<Run>> byFloor;
            for(int i=0;i<(int)c.students.size();++i) {
                if(y.prevId[i]>=0 || y.nextId[i]<0)continue;
                for(int j=i;j>=0;j=y.nextId[j]) {
                    int r=y.room[j],p=y.prevId[j];
                    h=lastYear(t,j);
                    if(!available(j))continue;
                    auto& seq=byFloor[{h,floor[r]}];
                    if(seq.empty() || seq.back().ids.back()!=p || edge(y.room[p],r) ||
                       seq.back().ids.size()>=8 || (pass%2 && rng()%6==0))seq.push_back(Run());
                    seq.back().ids.push_back(j);
                }
            }
            for(auto& entry:byFloor) {
                auto& seq=entry.second;
                auto position=[&](const Run& a) {
                    int x=c.rooms[y.room[a.ids.front()]].position;
                    int z=c.rooms[y.room[a.ids.back()]].position;
                    return x+z;
                };
                stable_sort(seq.begin(),seq.end(),[&](const Run& a,const Run& b) {
                    return position(a)<position(b);
                });
                int step=max(1,width/2);
                for(int k=-int(rng()%step);k+1<(int)seq.size();k+=step) {
                    Window w;w.first=t;w.last=entry.first.first;
                    int total=0;
                    for(int j=max(k,0);j<min(k+width,(int)seq.size());++j) {
                        if(total+(int)seq[j].ids.size()>56)break;
                        w.queues.push_back(seq[j]);total+=seq[j].ids.size();
                    }
                    if(w.queues.size()<2)continue;
                    // Adjacent indices in the mask correspond to adjacent IDs
                    // in a single intake, even when two departments interleave.
                    stable_sort(w.queues.begin(),w.queues.end(),[&](const Run& a,const Run& b) {
                        int i=a.ids.front(),j=b.ids.front();
                        return make_pair(y.dept[i],i)<make_pair(y.dept[j],j);
                    });
                    list.push_back(w);
                }
            }
        }
        shuffle(list.begin(),list.end(),rng);
        return list;
    }
    void run(int width,int passes,int budget,int flexibility,int mode) {
        mapDoors();
        limit=budget;flex=flexibility;
        local.assign(c.students.size(),-1);
        otherBad.resize(c.students.size());
        auto start=chrono::steady_clock::now();
        for(int pass=0;pass<passes;++pass) {
            auto work=mode?spatial(width,pass):windows(width,pass);
            for(auto& w:work) {
                t=w.first;h=w.last;
                ids.clear();runs.clear();hasNext=0;
                for(auto& seq:w.queues) {
                    Mask mask=0;
                    for(int i:seq.ids) {
                        int j=ids.size();
                        if(j && years[t].nextId[ids.back()]==i)hasNext|=bit(j-1);
                        local[i]=j;ids.push_back(i);mask|=bit(j);
                    }
                    runs.push_back(mask);
                }
                n=ids.size();all=bit(n)-1;
                prepareRooms();optimize();
                for(int i:ids)local[i]=-1;
            }
            double secs=chrono::duration<double>(chrono::steady_clock::now()-start).count();
            cerr<<"pass "<<pass+1<<" windows "<<solved<<" states "<<states<<" prunedLayers "<<truncated
                <<" rosters "<<rosters<<" improved "<<improved<<" ties "<<ties<<" largest "<<largest
                <<" change "<<change<<" sec "<<secs<<endl;
        }
    }
};

int main(int argc,char** argv) {
    if(argc<9) {
        cerr<<"usage: runs input start output seed queues passes states flexibility [spatial]"<<endl;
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
