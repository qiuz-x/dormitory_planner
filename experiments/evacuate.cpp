#include "../problem_168/bed_cycles.h"
#include "../problem_168/optimizer.h"
#include "reunion.h"

// Close a department floor gradually. Each cycle can spend part of
// the anticipated saving. Only the lowest true cost survives.
struct Evacuation : BedCycles {
    using BedCycles::BedCycles;
    int target,dept,level,force;
    bool solo=false;
    vector<Step> trail;
    bool canRelease(Stay s) const override {
        return (s.lo || previous[s.id]!=s.room) && s.hi>=target && s.lo<=target+1;
    }

    // The surcharge guides the path search. It never enters the reported score.
    int bias(int i,int r) const {
        if(floor[r]!=level)return 0;
        if(years[target].dept[i]==dept)return force;
        if(solo && c.survey[i].companyType==2)return min(force,c.survey[i].companyCost);
        return 0;
    }

    int single(Stay s,int r) override {
        for(int t=s.lo;t<=s.hi;++t)
            if(!years[t].floorCount[years[t].dept[s.id]][floor[r]])return INF;
        int price=BedCycles::single(s,r);
        if(s.lo<=target && target<=s.hi)price+=bias(s.id,r)-bias(s.id,s.room);
        return price;
    }

    bool commit(const vector<Step>& moves) override {
        int cost=trySteps(moves,false);
        if(cost>=1000000)return false;
        for(auto m:moves)if(m.t==target)cost+=bias(m.i,m.b)-bias(m.i,m.a);
        if(cost>0 || (cost==0 && rng()%tieRate))return false;
        trySteps(moves,true,true);
        trail.insert(trail.end(),moves.begin(),moves.end());
        return true;
    }

    // The local search uses only floors still occupied by each department.
    // Recheck its final moves on the original scoring object.
    void polish(int b,int rounds) {
        Json plan;
        for(int t=0;t<nYears;++t)plan["years"].push_back({{"placements",Json::object()}});
        exportPlan(plan);
        Optimizer a(c,plan,rng());
        a.init();
        a.cycles=a.guided=a.lookAhead=true;
        a.width=11;a.steps=800;a.depth=8;a.strength=3;
        for(int pass=0;pass<rounds;++pass) {
            vector<Optimizer::Goal> links,order;
            for(int t=target;t<nYears;++t) {
                auto& y=a.years[t];
                for(int r:blockRooms[b])for(int i:y.people[r]) {
                    int j=y.nextId[i];
                    if(j>=0 && a.edge(r,y.room[j]))order.push_back({t,i,j});
                    if(y.offered[i]>=0 && y.offered[i]!=r)links.push_back({t,i,-1});
                    for(int p:peers[i])if(i<p && y.room[p]>=0 && a.dist(r,y.room[p]))
                        links.push_back({t,i,p});
                }
            }
            a.pairs=false;
            shuffle(order.begin(),order.end(),rng);
            for(auto g:order)a.fix(g);
            a.pairs=true;
            shuffle(links.begin(),links.end(),rng);
            for(auto g:links)a.fix(g);
        }
        a.exportPlan(plan);
        Reunion join(c,plan,rng());
        join.sweep(b);
        vector<Step> moves;
        for(int t=0;t<nYears;++t)for(int i=0;i<int(c.students.size());++i) {
            int r=years[t].room[i],q=join.years[t].room[i];
            if(r!=q)moves.push_back({t,i,-1,r,q});
        }
        if(trySteps(moves)!=a.change+join.change)throw runtime_error("polish cost");
        trail.insert(trail.end(),moves.begin(),moves.end());
    }

    struct Task { int year,department,floor,block; };
    vector<Task> candidates(int maxNew) {
        vector<Task> list;
        for(int t=0;t<nYears;++t) {
            auto& y=years[t];
            map<pair<int,int>,vector<int>> locations;
            for(int i=0;i<int(y.room.size());++i)if(y.room[i]>=0)
                locations[{y.dept[i],floor[y.room[i]]}].push_back(i);
            for(const auto& v:locations) {
                int f=v.first.second,d=v.first.first;
                auto& ids=v.second;
                int b=c.rooms[y.room[ids.front()]].block;
                int ordered=0;
                bool ok=true;
                for(int i:ids) {
                    int a=t,z=t,r=y.room[i];
                    while(a && years[a-1].room[i]==r)--a;
                    while(z+1<nYears && years[z+1].room[i]==r)++z;
                    if(!a && previous[i]==r)ok=false;
                    for(int k=a;k<=z;++k)if(years[k].locked[i])ok=false;
                    if(years[a].prevId[i]>=0 || years[a].nextId[i]>=0)++ordered;
                    if(!ok)break;
                    bool possible=false;
                    for(int q:blockRooms[b])if(floor[q]!=f && (!c.students[i].access || c.rooms[q].access)) {
                        bool allowed=true;
                        for(int k=a;k<=z;++k)if(!years[k].beds[q] || !years[k].floorCount[years[k].dept[i]][floor[q]])allowed=false;
                        if(allowed) {possible=true;break;}
                    }
                    if(!possible) {ok=false;break;}
                }
                if(ok && 100*ordered<=maxNew*int(ids.size()))list.push_back({t,d,f,b});
            }
        }
        shuffle(list.begin(),list.end(),rng);
        stable_sort(list.begin(),list.end(),[&](const Task& a,const Task& b){
            return a.year>b.year;
        });
        return list;
    }
    void test(Task q,int rounds,int sample,int repair) {
        int b=q.block;
        target=q.year;dept=q.department;level=q.floor;
        auto& y=years[target];
        auto& count=y.floorCount[dept][level];
        if(!count)return;
        int departments=0;
        for(auto& row:y.floorCount)departments+=row[level]>0;
        solo=departments==2;
        int before=change,least=change,start=count,keep=0;
        trail.clear();
        vector<int> rooms;
        for(int r:blockRooms[b])if(y.beds[r])rooms.push_back(r);
        int plateau=0,lowest=count;
        for(int k=0;k<rounds;++k) {
            if(!count)force=0;
            else force=min(floorW,1+k*floorW/max(1,rounds*2/3));
            cutoff=max(2*orderW,2*force);
            int old=change,remain=count;
            shuffle(rooms.begin(),rooms.end(),rng);
            // Disjoint batches provide multiple exchange partners without
            // constructing a full graph for every repetitive iteration.
            int size=sample;
            if(!size || k%6==5 || (!count && k%3==0))size=rooms.size();
            for(int l=0;l<int(rooms.size());l+=size) {
                vector<int> panel(rooms.begin()+l,rooms.begin()+min(l+size,int(rooms.size())));
                for(int r:panel)used[r]=false;
                search(panel);
            }
            lowest=min(lowest,count);
            if(change<least) {least=change;keep=trail.size();}
            if(change<old || count<remain)plateau=0;
            else ++plateau;
            if(!count && plateau>=5)break;
        }
        if(!count && repair) {
            polish(b,repair);
            if(change<least) {least=change;keep=trail.size();}
        }
        cerr<<c.blocks[b].id<<" year "<<target<<" floor "<<level<<" dept "<<dept
            <<" residents "<<start<<" min "<<lowest<<" end "<<count<<" delta "<<change-before<<" save "<<before-least<<endl;
        vector<Step> restore;
        for(int k=int(trail.size())-1;k>=keep;--k) {
            auto s=trail[k];swap(s.a,s.b);restore.push_back(s);
        }
        trySteps(restore,true,true);
        if(change!=least)throw runtime_error("rollback");
    }
    void run(int limit,int rounds,int size,int newRatio,int repair) {
        initialize();
        tieRate=3;
        auto list=candidates(newRatio);
        cerr<<"candidates "<<list.size()<<endl;
        for(int k=0;k<min(limit,int(list.size()));++k)test(list[k],rounds,size,repair);
    }
};
int main(int argc,char** argv) {
    Json data,plan;
    ifstream(argv[1])>>data;ifstream(argv[2])>>plan;
    Campus c(data);c.readSurveys();
    Evacuation s(c,plan,stoi(argv[4]));
    auto initial=s.totalLoss();
    s.run(stoi(argv[5]),stoi(argv[6]),stoi(argv[7]),stoi(argv[8]),stoi(argv[9]));
    s.finish(plan,initial);
    ofstream out(argv[3]);out<<plan.dump()<<'\n';
}
