#include <sstream>
#include "closure.h"

// Generate a different floor layout. It can initially be more expensive.
// Keep its output separate until the subsequent room search finishes.
struct Zone : Bridge {
    using Bridge::Bridge;
    void policy(int b,int t,int argc,char** argv) {
        vector<int> levels;
        for(int r:blockRooms[b])levels.push_back(floor[r]);
        sort(levels.begin(),levels.end());
        levels.erase(unique(levels.begin(),levels.end()),levels.end());
        allowed.assign(years.back().floorCount.size(),vector<char>(levels.back()+1));
        mixed.resize(levels.back()+1);

        // Department names use the same order as the input after transfers.
        map<string,int> dept;
        vector<string> name;
        for(auto& student:c.students)name.push_back(student.department);
        for(int k=0;k<int(years.size());++k) {
            const auto& tr=c.input.at("years").at(k).at("transfers");
            for(auto it=tr.begin();it!=tr.end();++it)name[c.studentId.at(it.key())]=it.value().get<string>();
            for(int i=0;i<int(name.size());++i)if(years[k].room[i]>=0)dept[name[i]]=years[k].dept[i];
        }
        for(int j=11;j<argc;++j) {
            string a=argv[j];
            int p=a.find('='),d=dept.at(a.substr(0,p));
            stringstream ss(a.substr(p+1));
            int n;
            while(ss>>n) {
                int f=levels.at(n-1);
                allowed[d][f]=1;
                ++mixed[f];
                if(ss.peek()==',')ss.get();
            }
        }
        pressure=120;
        build(t,b);
        for(auto s:spans) {
            int value=0,i=s.i;
            if(s.t<end)for(int k=s.t;k<=s.z;++k) {
                auto& y=years[k];
                if(c.survey[i].companyType==2)value+=c.survey[i].companyCost;
                for(int j:peers[i])if(y.room[j]>=0 && c.rooms[y.room[j]].block==b && y.dept[i]!=y.dept[j])value+=peerW;
            }
            need.push_back(value);
        }
    }
    vector<int> positions() {
        vector<int> out;
        for(auto s:spans)out.push_back(years[s.t].room[s.i]);
        return out;
    }
    void jump(const vector<int>& pos) {
        for(int j=0;j<int(spans.size());++j)if(years[spans[j].t].room[spans[j].i]!=pos[j])apply(spans[j],pos[j]);
    }
    bool sweep(int budget,string stop,double heat) {
        pending=0;
        for(int j=0;j<int(spans.size());++j)pending+=outside(j,years[spans[j].t].room[spans[j].i]);
        int low=pending?INF:change;
        vector<int> best=positions();
        for(int n=0;n<budget && !activeIds.empty();++n) {
            if(n%20000==0) {
                if(ifstream(stop)){jump(best);return false;}
                refresh();
            }
            double progress=double(n)/budget;
            weight=max(0.,.82-1.85*progress);
            if(!attempt(heat*exp(-2.25*progress)))continue;
            if(pending)continue;
            if(change<low || (change==low && !pick(1800))) {
                low=change;
                best=positions();
            }
        }
        jump(best);
        return true;
    }
    void search(int budget,string stop,double heat,int rounds) {
        for(int r=0;r<rounds;++r) {
            if(!sweep(budget,stop,r==0?heat:heat*.54))break;
            cerr<<"cycle "<<r<<" pending "<<pending<<" delta "<<change<<endl;
            if(pending)break;
        }
    }
};
int main(int argc,char** argv) {
    Json data,plan;
    ifstream(argv[1])>>data;ifstream(argv[2])>>plan;
    Campus c(data);c.readSurveys();
    Zone solver(c,plan,stoi(argv[4]));
    auto before=solver.totalLoss();
    solver.policy(c.blockId.at(argv[8]),stoi(argv[7])-solver.years.front().year,argc,argv);
    solver.search(stoi(argv[5]),argv[6],stod(argv[9]),stoi(argv[10]));
    solver.exportPlan(plan);
    long long cost=RankingSearch(c,plan,0).totalLoss();
    if(cost!=before+solver.change)throw runtime_error("inconsistent score");
    cerr<<"cost "<<cost<<endl;
    ofstream(argv[3])<<plan.dump()<<'\n';
}
