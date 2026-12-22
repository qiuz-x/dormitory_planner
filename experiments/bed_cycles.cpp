#include "../problem_168/bed_cycles.h"

struct Pass : BedCycles {
    using BedCycles::BedCycles;
    bool fast=false;
    // Only skip costly departures in a fast pass. The full pass is still
    // needed, since one move can also help other rooms in the cycle.
    bool canRelease(Stay s) const override {
        if(!fast)return BedCycles::canRelease(s);
        if(s.lo || previous[s.id]!=s.room)return true;
        if(local)return false;
        int r=s.room;
        for(int j:previousPeople[r]) {
            int q=years[0].room[j];
            if(q>=0 && q!=r && c.rooms[q].block==c.rooms[r].block)return true;
        }
        int gain=2*orderW;
        for(int t=0;t<=s.hi;++t) {
            auto& y=years[t];
            if(y.floorCount[y.dept[s.id]][floor[r]]==1)return true;
            for(int h:y.people[r]) {
                gain+=y.wish[h]+future(t,r,h);
                if(y.unhappy[h] && unhappyYears[h]>1)gain+=unhappyW;
            }
        }
        return gain>=openW+moveW || years[0].transfer[s.id];
    }
};

// bed_cycles INPUT START OUTPUT [seed [rounds [fast] [staged]]]
int main(int argc,char** argv) {
    Json data,plan;
    ifstream(argv[1])>>data;
    ifstream(argv[2])>>plan;
    Campus campus(data);
    campus.readSurveys();
    Pass solver(campus,plan,argc>4?stoi(argv[4]):1);
    for(int i=6;i<argc;++i) {
        if(string(argv[i])=="fast")solver.fast=true;
        if(string(argv[i])=="staged")solver.staged=true;
    }
    long long initial=solver.totalLoss();
    solver.run(argc>5?stoi(argv[5]):1);
    solver.finish(plan,initial);
    ofstream out(argv[3]);
    out<<plan.dump()<<'\n';
    return out?0:1;
}
