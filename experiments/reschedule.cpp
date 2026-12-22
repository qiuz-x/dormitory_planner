#include "../problem_168/ranking_search.h"

struct Prospects : RankingSearch {
    using RankingSearch::RankingSearch;
    struct Opening {
        int job,from,to,gain;
        vector<Step> fill;
    };
    vector<Opening> candidates;
    // Only occupying the last empty year can create a new repair cost.
    int planned(const RepairJob& job) {
        int z=-1;
        for(int t=job.first;t<=job.last;++t)if(!job.occupancy[t]) {
            if(z!=-1)return -1;
            z=t;
        }
        return z;
    }
    bool movable(int t,int i) {
        int r=years[t].room[i],a=t,b=t;
        while(a>0 && years[a-1].room[i]==r)--a;
        while(b+1<int(years.size()) && years[b+1].room[i]==r)++b;
        if(!a && previous[i]==r)return false;
        for(int k=a;k<=b;++k)if(years[k].locked[i])return false;
        return true;
    }
    void collect(int h,int u,int v) {
        auto& job=jobs[h];
        for(int r:job.rooms)for(int i:years[v].people[r])if(!movable(v,i))return;
        Opening best{h,u,v,0,{}};
        for(int r:job.rooms) {
            auto& y=years[u];
            if(!y.beds[r])continue;
            for(int q:blockRooms[c.rooms[r].block])if(q!=r) {
                auto ids=y.people[q];
                for(int i:ids) {
                    if(c.students[i].access && !c.rooms[r].access)continue;
                    int a=u,b=u;
                    while(a>0 && years[a-1].room[i]==q)--a;
                    while(b+1<int(years.size()) && years[b+1].room[i]==q)++b;
                    if(a<=v && v<=b)continue;
                    vector<Step> steps;
                    for(int k=a;k<=b;++k) {
                        auto& z=years[k];
                        if(z.locked[i] || int(z.people[r].size())>=z.beds[r])break;
                        steps.push_back({k,i,-1,q,r});
                    }
                    if(int(steps.size())!=b-a+1)continue;
                    // Give back the repair fee provisionally. Clearing the
                    // replacement date is the second part of this move.
                    int gain=repairW-trySteps(steps,false);
                    if(gain>best.gain || (gain==best.gain && rng()%2))best={h,u,v,gain,steps};
                }
            }
        }
        candidates.push_back(best);
    }
    void enumerate() {
        for(int h=0;h<int(jobs.size());++h) {
            auto& job=jobs[h];
            int t=planned(job);
            if(t<0)continue;
            for(int k=job.first;k<=job.last;++k)if(k!=t)collect(h,t,k);
        }
        stable_sort(candidates.begin(),candidates.end(),[](const Opening& a,const Opening& b){return a.gain>b.gain;});
    }
};


// Force a different year for a repair, recover a useful stay, then
// rehouse all affected admissions. Room choices apply to a whole stay.
struct Sweep: Prospects {
    using Prospects::Prospects;
    int pick(int n){return rng()%n;}
    int year;
    vector<int> lo,hi,room,ids,focus,left,right;
    vector<vector<int>> options;
    vector<char> site;
    bool setup(const Opening& x,bool across) {
        auto& job=jobs[x.job];year=x.to;
        int b=c.rooms[job.rooms[0]].block;
        site.assign(c.rooms.size(),false);
        set<int> floors;
        for(int r:job.rooms){site[r]=true;floors.insert(floor[r]);}
        lo.assign(c.students.size(),-1);hi=room=lo;
        left.assign(c.rooms.size(),-1);right=left;
        map<pair<int,int>,int> seq;
        ids.clear();focus.clear();
        options.assign(years.back().floorCount.size(),{});
        for(int r:blockRooms[b]) {
            if(!across && !floors.count(floor[r]))continue;
            seq[{floor[r],c.rooms[r].position}]=r;
            for(int d=0;d<int(options.size());++d)
                if(years[year].floorCount[d][floor[r]])options[d].push_back(r);
            for(int t=0;t<int(years.size());++t)for(int i:years[t].people[r]) {
                if(t && years[t-1].room[i]==r)continue;
                int u=t;
                while(u+1<int(years.size()) && years[u+1].room[i]==r)++u;
                bool forced=site[r] && t<=year && year<=u;
                bool ok=i!=x.fill.front().i && (t?years[t-1].room[i]:previous[i])<0
                    && (u+1==int(years.size()) || years[u+1].room[i]<0);
                for(int k=t;k<=u;++k)if(years[k].locked[i])ok=false;
                if(forced && !ok)return false;
                if(!ok || u<year-1)continue;
                int d=years[t].dept[i];
                if(d>=int(years[year].floorCount.size()) || !years[year].floorCount[d][floor[r]])continue;
                if(forced)focus.push_back(i);
                ids.push_back(i);
                lo[i]=t;hi[i]=u;room[i]=r;
            }
        }
        for(auto p:seq) {
            auto q=p.first;--q.second;
            if(seq.count(q)){left[p.second]=seq[q];right[seq[q]]=p.second;}
        }
        return !focus.empty();
    }
    bool legal(int i,int r) {
        if(i<0 || lo[i]<0 || r<0 || (c.students[i].access && !c.rooms[r].access))return false;
        if(site[r] && lo[i]<=year && year<=hi[i])return false;
        for(int k=lo[i];k<=hi[i];++k) {
            auto& y=years[k];
            if(!y.beds[r] || !y.floorCount[y.dept[i]][floor[r]])return false;
        }
        return true;
    }
    void put(int i,int r) {
        if(i<0)return;
        for(int k=lo[i];k<=hi[i];++k)edit(k,i,-1,r);
        room[i]=r;
    }
    // A swap changes the load only in years in which one of the two
    // residents is present without the other.
    int diff(int i,int j,int a,int r) {
        int v=0;
        for(int k=lo[i];k<=hi[i];++k) {
            if(j>=0 && k>=lo[j] && k<=hi[j])continue;
            auto& y=years[k];
            v+=(int(y.people[r].size())>=y.beds[r])-(int(y.people[a].size())>y.beds[a]);
        }
        if(j>=0)for(int k=lo[j];k<=hi[j];++k)if(k<lo[i] || k>hi[i]) {
            auto& y=years[k];
            v+=(int(y.people[a].size())>=y.beds[a])-(int(y.people[r].size())>y.beds[r]);
        }
        return v;
    }
    int dest(int i) {
        auto& y=years[lo[i]];
        auto& list=options[y.dept[i]];
        if(pick(2)) {
            bool dir=pick(2);
            int j=dir?y.prevId[i]:y.nextId[i];
            if(j>=0) {
                int r=y.room[j];
                if(left[r]>=0 || right[r]>=0)return pick(2)?r:dir?right[r]:left[r];
            }
        }
        if(list.empty())return -1;
        return list[pick(list.size())];
    }
    bool anneal(const Opening& x,int budget,const char* stop) {
        int excess=0,low=1000000;
        auto& job=jobs[x.job];
        vector<int> best;
        for(int z=0;z<budget;++z) {
            if(z%50000==0 && ifstream(stop))break;
            double p=double(z)/budget;
            int leftBeds=job.occupancy[year];
            int i=leftBeds && pick(3)==0?focus[pick(focus.size())]:ids[pick(ids.size())];
            int a=room[i],r=dest(i);
            if(r==a || !legal(i,r))continue;
            int j=-1;
            auto& y=years[lo[i]+pick(hi[i]-lo[i]+1)];
            if(!y.people[r].empty() && (int(y.people[r].size())>=y.beds[r]?pick(6):pick(2))) {
                j=y.people[r][pick(y.people[r].size())];
                if(!legal(j,a))continue;
            }
            int more=diff(i,j,a,r);
            if(p>.55 && more>0)continue;
            int was=change;
            put(i,r);put(j,a);
            int now=job.occupancy[year];
            double score=change-was+(now-leftBeds)*(12.+90.*p)+more*(6.+65.*p);
            double temp=4.2*exp(-2.4*p);
            if(score>0 && rng()>rng.max()*exp(-score/temp)) {
                put(j,r);put(i,a);
            } else {
                excess+=more;
                if(!excess && !now && change<low){low=change;best=room;}
            }
        }
        if(best.empty())return false;
        for(int i:ids)if(room[i]!=best[i])put(i,best[i]);
        return true;
    }
};
// reschedule INPUT START OUTPUT SEED STEPS STOP [across] [candidate]
int main(int argc,char** argv) {
    Json input,plan;ifstream(argv[1])>>input;ifstream(argv[2])>>plan;
    Campus c(input);c.readSurveys();
    int seed=stoi(argv[4]),budget=stoi(argv[5]);
    Sweep s(c,plan,seed);
    long long before=s.totalLoss();
    bool across=false,keepTrial=false;
    for(int i=7;i<argc;++i) {
        if(string(argv[i])=="across")across=true;
        if(string(argv[i])=="candidate")keepTrial=true;
    }
    s.enumerate();
    Json out=plan;
    int best=keepTrial?10000000:0;
    for(auto& x:s.candidates) {
        if(ifstream{argv[6]})break;
        if(!x.gain)break;
        const auto& job=s.jobs[x.job];
        if(!s.setup(x,across))continue;
        auto start=s.room;
        s.trySteps(x.fill,true,true);
        if(s.anneal(x,budget,argv[6])) {
            cerr<<c.rooms[job.rooms[0]].id<<" "<<s.ids.size()<<" stays, gain "<<x.gain<<" final delta "<<s.change<<endl;
            if(s.change<best){s.exportPlan(out);best=s.change;}
        }
        for(int i:s.ids)if(s.room[i]!=start[i])s.put(i,start[i]);
        vector<RankingSearch::Step> undo;
        for(auto p:x.fill){swap(p.a,p.b);undo.push_back(p);}
        s.trySteps(undo,true,true);
        if(s.change)throw runtime_error("rollback");
    }
    long long after=RankingSearch(c,out,0).totalLoss();
    cerr<<"penalty "<<before<<" -> "<<after<<endl;
    if(best<10000000 && after!=before+best)throw runtime_error("cost");
    ofstream(argv[3])<<out.dump()<<'\n';
}
