// Try to connect a pair, then look for a vacancy cycle before undoing the move.
#include "optimizer.h"
#include "bed_cycles.h"

struct PanelSearch : Optimizer {
    using Optimizer::Optimizer;

    // Include the side effects of a repair and a few alternative destinations.
    vector<int> panel(int block,int limit) {
        vector<int> rooms;
        auto add=[&](int r) {
            if(r<0 || c.rooms[r].block!=block || int(rooms.size())>=limit)return;
            if(find(rooms.begin(),rooms.end(),r)==rooms.end())rooms.push_back(r);
        };
        for(auto q:frontier(0)) {
            auto& y=years[q.year];
            int r=y.room[q.person];
            add(r);
            if(q.room>=0)add(q.room);
            else {
                int s=y.room[y.nextId[q.person]];
                add(s);add(right[r]);add(left[s]);
            }
        }
        for(auto s:logbook) {add(s.a);add(s.b);}
        int n=rooms.size();
        for(int k=0;k<n;++k) {add(left[rooms[k]]);add(right[rooms[k]]);}
        auto candidates=blockRooms[block];
        shuffle(candidates.begin(),candidates.end(),rng);
        for(int r:candidates) {
            if(int(rooms.size())>=limit)break;
            add(r);
        }
        return rooms;
    }

    // Both searches start from the same layout. Keep the cycle solver on
    // the original layout until an entire repair is accepted.
    void tryCycles(BedCycles& beds,const vector<int>& rooms) {
        beds.trySteps(logbook,true,true);
        for(int r:rooms)beds.used[r]=false;
        beds.search(rooms);
        vector<Step> moves;
        for(int t=0;t<int(years.size());++t)
            for(int r:rooms)for(int i:beds.years[t].people[r]) {
                int old=years[t].room[i];
                if(old!=r)moves.push_back({t,i,-1,old,r});
            }
        trySteps(moves,true,true);
        logbook.insert(logbook.end(),moves.begin(),moves.end());
        vector<Step> back;
        for(auto p=logbook.rbegin();p!=logbook.rend();++p)
            back.push_back({p->t,p->i,-1,p->b,p->a});
        beds.trySteps(back,true,true);
    }

    void improve(BedCycles& beds,int limit) {
        init();beds.initialize();
        guided=lookAhead=true;cycles=true;
        cutoff=3*orderW+peerW;
        strength=3;depth=8;steps=950;
        vector<Goal> gaps;
        for(int t=0;t<int(years.size());++t) {
            auto& y=years[t];
            for(int i=0;i<int(y.room.size());++i) {
                int j=y.nextId[i];
                if(j>=0 && edge(y.room[i],y.room[j]))gaps.push_back({t,i,j});
            }
        }
        shuffle(gaps.begin(),gaps.end(),rng);
        for(auto g:gaps) {
            auto& y=years[g.t];
            int r=y.room[g.i];
            if(!edge(r,y.room[g.j]))continue;
            logbook.clear();
            int initial=change;
            focus=g.i;extra=strength;
            region({g.t,g.i,-1},10+pick(4),steps,5);
            focus=-1;extra=0;
            if(logbook.empty())continue;
            if(change>initial+2*orderW) {undo(0);continue;}
            if(change>=initial && !edge(y.room[g.i],y.room[g.j]))
                tryCycles(beds,panel(c.rooms[r].block,limit));
            if(change>initial)settle(initial);
            beds.trySteps(logbook,true,true);
            if(beds.change!=change)throw runtime_error("inconsistent cycle repair");
        }
    }
};

int main(int argc,char** argv) {
    Json data,plan;
    ifstream(argv[1])>>data;
    ifstream(argv[2])>>plan;
    Campus campus(data);
    campus.readSurveys();
    int seed=argc>4?stoi(argv[4]):1;
    PanelSearch solver(campus,plan,seed);
    BedCycles beds(campus,plan,seed+1);
    auto base=solver.totalLoss();
    solver.improve(beds,argc>5?stoi(argv[5]):24);
    solver.finish(plan,base);
    ofstream out(argv[3]);
    out<<plan.dump()<<'\n';
}
