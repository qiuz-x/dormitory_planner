#include "../problem_168/optimizer.h"

// Increase the price of a repeatedly broken link, repair the newly
// affected rooms, then remove all temporary charges before finishing.
struct Guided : Optimizer {
    using Optimizer::Optimizer;
    enum { Order=-1, Offer=-2, Survey=-3 };
    struct Task {int year,i,j;};
    vector<Task> charged;
    vector<int> order;
    vector<vector<int>> offer;
    map<pair<int,int>,int> peer;

    int orderPrice(int i,int r,int q) const override {
        return edge(r,q)?orderW+order[i]:0;
    }
    int offerPrice(int t,int i) const override {
        return offerW+offer[t][i];
    }
    int weight(int i,int j) const override {
        auto p=peer.find(minmax(i,j));
        return peerW+(p==peer.end()?0:p->second);
    }
    int& tax(Task p) {
        if(p.j==Order)return order[p.i];
        if(p.j==Offer)return offer[p.year][p.i];
        return peer[minmax(p.i,p.j)];
    }
    int unitCost(Task p) const {
        if(p.j==Order)return orderW;
        if(p.j==Offer)return offerW;
        return peerW;
    }
    void charge(Task p) {
        if(p.j==Survey)return;
        int& w=tax(p);
        if(!w)charged.push_back(p);
        int unit=unitCost(p);
        w=min(3*unit,w+max(1,unit/2));
    }
    void clear() {
        for(auto p:charged)tax(p)=0;
        charged.clear();peer.clear();
    }
    int distance(Task p) const {
        int i=p.i,j=p.j;
        const auto& y=years[p.year];
        if(j==Order)return !!edge(y.room[i],y.room[y.nextId[i]]);
        if(j==Offer)return y.room[i]!=y.offered[i];
        int units=0;
        for(const auto& v:years)if(v.room[i]>=0 && v.room[j]>=0)
            units+=dist(v.room[i],v.room[j]);
        return units;
    }
    int estimate() {
        int value=change;
        for(auto p:charged)value+=distance(p)*tax(p);
        return value;
    }

    // The saved rooms and survey costs are the baseline for one walk.
    // Commit only the affected entries when the walk ends.
    vector<vector<int>> rooms,wishes,reference;
    bool betterInReference(Task p) const {
        auto& y=years[p.year];
        auto& ref=reference[p.year];
        int i=p.i,j=p.j;
        if(j==Order)return !edge(ref[i],ref[y.nextId[i]]);
        if(j==Offer)return ref[i]==y.offered[i];
        return dist(ref[i],ref[j])<dist(y.room[i],y.room[j]);
    }
    vector<Task> losses(bool commit) {
        vector<Task> out;
        set<pair<int,int>> seen;
        for(auto s:logbook) {
            int t=s.t,i=s.i;
            auto& y=years[t];
            if(commit)rooms[t][i]=y.room[i];
            else if(rooms[t][i]!=y.room[i]) {
                for(int a:{i,y.prevId[i]})if(a>=0 && y.nextId[a]>=0) {
                    int b=y.nextId[a];
                    if(edge(y.room[a],y.room[b]) && !edge(rooms[t][a],rooms[t][b]))
                        out.push_back({t,a,Order});
                }
                if(y.offered[i]==rooms[t][i])out.push_back({t,i,Offer});
                for(int j:peers[i])if(y.room[j]>=0 &&
                    dist(y.room[i],y.room[j])>dist(rooms[t][i],rooms[t][j]))
                    out.push_back({t,i,j});
            }
            // Also check roommates who did not move, including next year
            // when the current room closes.
            for(int r:{s.a,s.b})if(seen.insert({t,r}).second)for(int h:y.people[r]) {
                int end=t;
                if(t+1<int(years.size()) && c.survey[h].keep)++end;
                for(int k=t;k<=end;++k) {
                    int cost=years[k].wish[h];
                    if(commit)wishes[k][h]=cost;
                    else if(cost>wishes[k][h])out.push_back({k,h,Survey});
                }
            }
        }
        return out;
    }
    void repair(Task p,int sweeps) {
        auto& y=years[p.year];
        int i=p.i,j=p.j,r=-1;
        if(j==Survey) {
            priority=i;r=y.room[i];
            auto& pool=blockRooms[c.rooms[r].block];
            if(pick(2))for(int k=0;k<12;++k) {
                int q=pool[pick(pool.size())];
                if(y.beds[q] && y.floorCount[y.dept[i]][floor[q]]) {r=q;break;}
            }
        } else if(j!=Order) {
            friendA=i;friendB=j;
            r=j==Offer?y.offered[i]:y.room[j];
        }
        const vector<int>* other=nullptr;
        if(!reference.empty() && pick(3))other=&reference[p.year];
        region({p.year,i,r},width-2+pick(5),sweeps,3+pick(4),other);
        priority=friendA=friendB=-1;
    }

    // Try a few windows first. Only pay for a longer walk when the
    // targeted edge improved and a new loss still needs repairing.
    int windows=0,hits=0,kept=0;
    void walkFrom(Task root,int barrier) {
        int start=distance(root);
        if(!start)return;
        logbook.clear();
        int base=change,keep=0;
        charged.push_back(root);
        tax(root)=min(barrier+1,2*unitCost(root));
        for(int k=0;k<3;++k) {
            int off=logbook.size();
            repair(root,steps);++windows;
            if(change>base+barrier || (change>base && distance(root)>=start))undo(off);
            if(change<=base)keep=logbook.size();
            if(change<base || distance(root)<start)break;
            charge(root);
        }
        if(distance(root)<start)++hits;
        for(int k=0;k<depth && change>base;++k) {
            if(k==depth*2/3)clear();
            auto todo=losses(false);
            if(todo.empty())break;
            auto p=todo[pick(todo.size())];
            if(k<depth*2/3)charge(p);
            int old=change,cost=estimate(),off=logbook.size();
            repair(p,steps*2/3);++windows;
            if(change>base+barrier || (change>=old && estimate()>cost))undo(off);
            if(change<=base)keep=logbook.size();
        }
        clear();undo(keep);
        if(distance(root)<start)++kept;
        losses(true);
    }
    void prepare() {
        init();guided=cycles=lookAhead=true;extra=3;
        order.resize(c.students.size());offer.assign(years.size(),order);
        for(auto& y:years) {
            rooms.push_back(y.room);
            wishes.push_back(y.wish);
        }
    }
    void addTasks(vector<Task>& todo,int t,int i) {
        auto& y=years[t];
        int r=y.room[i],q=y.offered[i],j=y.nextId[i];
        if(r<0)return;
        int b=c.rooms[r].block;
        if(j>=0 && edge(r,y.room[j]))todo.push_back({t,i,Order});
        if(q>=0 && r!=q && c.rooms[q].block==b && y.floorCount[y.dept[i]][floor[q]])
            todo.push_back({t,i,Offer});
        for(int a:peers[i])if(a>i && y.room[a]>=0 &&
            c.rooms[y.room[a]].block==b && dist(r,y.room[a])) {
            if(t && years[t-1].room[i]==r && years[t-1].room[a]==y.room[a])continue;
            todo.push_back({t,i,a});
        }
    }
    void run(int limit,int barrier) {
        prepare();
        vector<Task> todo;
        for(int t=0;t<int(years.size());++t)
            for(int i=0;i<int(years[t].room.size());++i)addTasks(todo,t,i);
        shuffle(todo.begin(),todo.end(),rng);
        if(!reference.empty())
            stable_partition(todo.begin(),todo.end(),[&](Task p){return betterInReference(p);});
        for(int k=0;k<min(limit,int(todo.size()));++k)walkFrom(todo[k],barrier*orderW);
        cerr<<"windows "<<windows<<" hits "<<hits<<" kept "<<kept<<endl;
    }

    // Late acceptance. A short setback can be useful if it repairs a link.
    // Compare against the score one period ago and remember the best prefix.
    vector<Task> tasks(int block) {
        vector<Task> todo;
        for(int t=0;t<int(years.size());++t)
            for(int r:blockRooms[block])for(int i:years[t].people[r])addTasks(todo,t,i);
        return todo;
    }
    void walkBlock(int block,int budget,int delay,int margin) {
        auto todo=tasks(block);
        if(todo.empty())return;
        int base=change,age=0;
        logbook.clear();
        vector<int> history(delay,base+margin);
        for(int k=0;k<budget;++k) {
            if(k && k%delay==0) {
                todo=tasks(block);
                if(todo.empty())break;
            }
            bool cool=budget-k<=delay || age>delay*2;
            auto urgent=losses(false);
            Task p=todo[pick(todo.size())];
            if(!urgent.empty() && (cool || pick(4)))p=urgent[pick(urgent.size())];
            if(p.j!=Survey && !distance(p))continue;
            int old=change,mark=logbook.size();
            if(!cool && p.j!=Survey) {
                charged.push_back(p);
                tax(p)=unitCost(p)*(1+pick(3));
            }
            width=9+pick(6);
            repair(p,steps);++windows;
            clear();
            int& past=history[k%delay];
            if(change>old && (cool || change>past || change>base+margin))undo(mark);
            past=change;
            if(change<=base) {
                if(change<base)++kept;
                base=change;age=0;
                losses(true);logbook.clear();
            } else if(++age>=delay*3) {
                undo(0);age=0;
            }
            // Restart the history after a run of equal scores.
            if(!age && !cool && (k+1)%delay==0)fill(history.begin(),history.end(),base+margin);
        }
        undo(0);
    }
    void lateAcceptance(int length,int delay,int barrier) {
        prepare();
        // Share the window budget in proportion to outstanding requests.
        int total=0;
        vector<int> weight;
        for(int b=0;b<int(c.blocks.size());++b) {
            int count=tasks(b).size();
            weight.push_back(count);total+=count;
        }
        for(int b=0;b<int(weight.size());++b)if(weight[b]) {
            int budget=max(2*delay,length*weight[b]/total);
            walkBlock(b,budget,delay,barrier*orderW);
        }
        cerr<<"windows "<<windows<<" improvements "<<kept<<endl;
    }
};

int main(int argc,char** argv) {
    Json data,plan;
    ifstream(argv[1])>>data;ifstream(argv[2])>>plan;
    Campus campus(data);campus.readSurveys();
    Guided s(campus,plan,stoi(argv[4]));
    auto initial=s.totalLoss();
    if(string(argv[5])=="history") {
        s.steps=stoi(argv[6]);
        s.lateAcceptance(stoi(argv[7]),stoi(argv[8]),stoi(argv[9]));
    } else {
        if(argc>10) {
            Json other;
            ifstream(argv[10])>>other;
            for(auto& y:other["years"])s.reference.push_back(campus.readRooms(y["placements"]));
        }
        s.width=stoi(argv[5]);s.steps=stoi(argv[6]);s.depth=stoi(argv[7]);
        s.run(stoi(argv[8]),stoi(argv[9]));
    }
    s.finish(plan,initial);
    ofstream out(argv[3]);out<<plan.dump()<<'\n';
}
