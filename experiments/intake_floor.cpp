#include "closure.h"

// Move a contiguous part of one intake to a shared floor. Other floors and
// the offers already honored remain in place.
struct Intake : Bridge {
    using Bridge::Bridge;

    // Newly admitted pairs with no other room constraint can move together.
    void unlock(int t) {
        auto& y=years[t];
        partner.assign(y.room.size(),-1);
        if(t+1!=int(years.size()))return;
        const auto& v=c.input.at("years").at(t);
        const auto& fixed=v.at("fixed");
        auto groups=v.value("roommate_groups",Json::array());
        vector<int> count(y.room.size());
        for(auto& g:groups)for(string id:g)++count[c.studentId.at(id)];
        for(auto& g:groups)if(g.size()==2) {
            int a=c.studentId.at(g.at(0).get<string>()),b=c.studentId.at(g.at(1).get<string>());
            if(count[a]>1 || count[b]>1 || fixed.contains(c.students[a].id) || fixed.contains(c.students[b].id))continue;
            if(c.students[a].first!=y.year || c.students[b].first!=y.year)continue;
            partner[a]=b;partner[b]=a;
            y.locked[a]=y.locked[b]=false;
        }
    }
    struct Target {vector<int> ids;int f;double rating;};
    vector<Target> proposals(int t,int b) {
        auto& y=years[t];
        map<int,vector<int>> intake;
        for(int i=0;i<int(y.room.size());++i)
            if(y.room[i]>=0 && c.rooms[y.room[i]].block==b && c.students[i].first==y.year)
                intake[y.dept[i]].push_back(i);
        vector<Target> result;
        for(auto& entry:intake) {
            auto& row=entry.second;
            vector<int> cut{0};
            for(int k=1;k<int(row.size());++k)if(edge(y.room[row[k-1]],y.room[row[k]]))cut.push_back(k);
            cut.push_back(row.size());
            for(int u=0;u+2<int(cut.size());++u)for(int v=u+2;v<int(cut.size()) && v<=u+5;++v) {
                set<int> fs;
                vector<int> part(row.begin()+cut[u],row.begin()+cut[v]);
                for(int i:part)fs.insert(floor[y.room[i]]);
                if(fs.size()<2)continue;
                for(int f:fs) {
                    int moved=0,gain=(v-u-1)*orderW,capacity=0;
                    bool ok=true,shared=false;
                    for(int r:blockRooms[b])if(floor[r]==f && y.beds[r]) {
                        capacity+=y.beds[r]-y.people[r].size();
                        for(int i:y.people[r]) {
                            if(y.dept[i]!=entry.first)shared=true;
                            if(at[t][i]>=0 && y.offered[i]!=r)++capacity;
                        }
                    }
                    for(int i:part) {
                        int r=y.room[i],j=at[t][i];
                        if(y.offered[i]==r || j<0) {
                            if(floor[r]!=f)ok=false;
                            continue;
                        }
                        --capacity;
                        if(floor[r]==f)continue;
                        ++moved;
                        bool room=false;
                        for(int q:choices[j])if(floor[q]==f){room=true;break;}
                        if(!room)ok=false;
                        if(c.survey[i].companyType==2) {
                            if(!shared)gain-=c.survey[i].companyCost;
                            else if(y.wish[i])gain+=min(y.wish[i],c.survey[i].companyCost);
                        }
                        for(int k:peers[i])if(y.room[k]>=0 && c.rooms[y.room[k]].block==b) {
                            int other=floor[y.room[k]];
                            if(find(part.begin(),part.end(),k)!=part.end())continue;
                            gain+=peerW*((other==f)-(other==floor[r]));
                        }
                    }
                    if(!ok || capacity<0 || !moved || gain<=0)continue;
                    double rate=gain/(1.+.12*moved);
                    rate*=.6+.8*pick(1000)/1000.;
                    result.push_back({part,f,rate});
                }
            }
        }
        sort(result.begin(),result.end(),[](const Target& a,const Target& b){return a.rating>b.rating;});
        return result;
    }
    void focusOn(int t,const Target& task) {
        auto& y=years[t];
        chosenFloor=task.f;
        require.assign(spans.size(),0);
        scope.assign(y.floorCount[0].size(),0);
        scope[chosenFloor]=1;
        for(int i:task.ids) {
            int j=at[t][i];
            if(j<0 || y.offered[i]==y.room[i])continue;
            require[j]=1;
            focusIds.push_back(j);
            scope[floor[y.room[i]]]=1;
        }
        activeIds.clear();
        for(int j=0;j<int(spans.size());++j) {
            auto s=spans[j];
            int r=years[s.t].room[s.i];
            if(!scope[floor[r]] || r==years[s.t].offered[s.i])continue;
            auto& opts=choices[j];
            opts.erase(remove_if(opts.begin(),opts.end(),[&](int r){return !scope[floor[r]];}),opts.end());
            if(opts.size()>1)activeIds.push_back(j);
        }
    }
};
int main(int argc,char** argv) {
    Json data,plan;
    ifstream(argv[1])>>data;ifstream(argv[2])>>plan;
    Campus c(data);c.readSurveys();
    int seed=stoi(argv[4]),budget=stoi(argv[5]);
    string stop=argv[6];
    int t=stoi(argv[7])-int(data.at("years").at(0).at("year"));
    int b=c.blockId.at(argv[8]);
    double heat=stod(argv[9]);
    Intake base(c,plan,seed);
    base.unlock(t);
    base.build(t,b);
    vector<Intake::Target> tasks;
    if(argc==11) {
        tasks=base.proposals(t,b);
        if(int(tasks.size())>stoi(argv[10]))tasks.resize(stoi(argv[10]));
    } else {
        // A one-based floor number and a department select a whole intake.
        set<int> floors;
        vector<int> ids;
        for(int r:base.blockRooms[b])floors.insert(base.floor[r]);
        vector<int> levels(floors.begin(),floors.end());
        for(int j:base.activeIds) {
            auto s=base.spans[j];
            if(s.t==t && c.students[s.i].first==base.years[t].year && c.students[s.i].department==argv[11])
                ids.push_back(s.i);
        }
        tasks.push_back({ids,levels.at(stoi(argv[10])-1),0});
    }
    for(auto& task:tasks) {
        if(ifstream(stop))break;
        Intake solver(c,plan,seed++);
        auto before=solver.totalLoss();
        solver.unlock(t);
        solver.build(t,b);
        solver.focusOn(t,task);
        if(solver.focusIds.empty())continue;
        solver.run(budget,stop,heat);
        solver.finish(plan,before);
    }
    ofstream(argv[3])<<plan.dump()<<'\n';
}
