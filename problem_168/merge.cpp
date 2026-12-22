#include "pool.h"

// With one candidate file, a common placement is a room name and a
// disagreement is a pair of room names. No student record is duplicated.
int main(int argc,char** argv) {
    if(argc<4) {
        cerr << "merge INPUT START OUTPUT [OTHER ...]\n";
        return 1;
    }
    Json data,plan;
    ifstream(argv[1]) >> data;
    ifstream(argv[2]) >> plan;
    Campus campus(data);
    campus.readSurveys();
    vector<vector<vector<int>>> donors;
    for(int k=4;k<max(argc,5);++k) {
        Json other;
        if(argc==4) {
            other=plan;
            int t=0;
            for(auto& y:plan["years"]) {
                auto& row=y["placements"];
                auto& alt=other["years"][t++]["placements"];
                for(auto it=row.begin();it!=row.end();++it) {
                    if(!it.value().is_array())continue;
                    auto choices=it.value();
                    it.value()=choices[0];
                    alt[it.key()]=choices[1];
                }
            }
        } else ifstream(argv[k]) >> other;
        vector<vector<int>> paths;
        for(const auto& y:other.at("years"))
            paths.push_back(campus.readRooms(y.at("placements")));
        donors.push_back(paths);
    }
    Pool pool(campus,plan,0);
    long long initial=pool.totalLoss();
    // Try the old parent again after a better donor has taken over.
    vector<vector<int>> first;
    for(const auto& y:pool.years)first.push_back(y.room);
    donors.push_back(first);
    int before;
    do {
        before=pool.change;
        for(const auto& paths:donors)pool.merge(paths);
    } while(pool.change<before);
    pool.finish(plan,initial);
    ofstream out(argv[3]);
    out << plan.dump() << '\n';
    return out ? 0 : 1;
}
