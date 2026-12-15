#include "../campus.h"
#include <tuple>

struct Autumn {
    vector<int> fixed, pinned;
    vector<char> transfer, open;
};

// Relax the shared constraints: each resident can use any eligible open room.
// Crossing to another room costs one if the old door is open and the resident
// has no department transfer. The first solution is allowed to use the old door.
int main(int argc, char** argv) {
    ifstream input(argv[1]);
    Json data; input >> data;
    Campus c(data);
    int n = c.students.size(), nr = c.rooms.size();
    vector<int> previous = c.readRooms(data.at("previous"));
    vector<string> department;
    for (const Student& s : c.students) department.push_back(s.department);
    string mode=argc>3 ? argv[3] : "free";
    vector<vector<int>> planned;
    if(argc>2) {
        ifstream planFile(argv[2]); Json plan; planFile>>plan;
        for(const Json& y:plan.at("years")) planned.push_back(c.readRooms(y.at("placements")));
    }
    vector<Autumn> years;
    vector<string> mask(nr);
    for (const Json& row : data.at("years")) {
        Autumn y;
        y.fixed = c.readRooms(row.at("fixed"));
        y.pinned.assign(n,-1);
        y.transfer.assign(n,false);
        const auto& pins = row.at("pinned_blocks");
        for (auto it=row.at("transfers").begin(); it!=row.at("transfers").end(); ++it) {
            int i=c.studentId.at(it.key());
            department[i]=it.value().get<string>();
            y.transfer[i]=true;
        }
        for(int i=0; i<n; ++i) {
            const string& d=department[i];
            const string& g=c.students[i].gender;
            if(pins.contains(d) && pins.at(d).contains(g))
                y.pinned[i]=c.blockId.at(pins.at(d).at(g).get<string>());
        }
        for(int r=0;r<nr;++r) {
            bool open=row.at("beds").value(c.rooms[r].id,c.rooms[r].beds)>0;
            y.open.push_back(open);mask[r]+=open?'1':'0';
        }
        years.push_back(y);
    }
    // Doors of the same block, access class and closure calendar are
    // interchangeable in this relaxation, except for named old and fixed rooms.
    set<tuple<int,bool,string>> seen;
    vector<int> standard;
    for(int r=0;r<nr;++r)
        if(seen.insert({mode=="floor"?c.rooms[r].floor:c.rooms[r].block,c.rooms[r].access,mask[r]}).second)
            standard.push_back(r);
    const int inf=1000000, start=data.at("years")[0].at("year");
    long long minimum=0;
    for(int i=0;i<n;++i) {
        const Student& s=c.students[i];
        vector<int> rooms=standard;
        if(previous[i]>=0) rooms.push_back(previous[i]);
        for(const Autumn& y:years) if(y.fixed[i]>=0) rooms.push_back(y.fixed[i]);
        if(mode=="room") for(const auto& y:planned) if(y[i]>=0) rooms.push_back(y[i]);
        sort(rooms.begin(),rooms.end());
        rooms.erase(unique(rooms.begin(),rooms.end()),rooms.end());
        vector<int> dp(rooms.size(),inf);
        bool continuing=previous[i]>=0;
        for(int r=0;r<(int)rooms.size();++r)
            if(rooms[r]==previous[i]) dp[r]=0;
        for(int t=0;t<(int)years.size();++t) {
            if(start+t<s.first || start+t>=s.end) continue;
            const Autumn& y=years[t];
            int switched=continuing?inf:0;
            for(int j=0;j<(int)rooms.size();++j)
                switched=min(switched,dp[j]+(y.open[rooms[j]] && !y.transfer[i]));
            for(int j=0;j<(int)rooms.size();++j) {
                int r=rooms[j], b=c.rooms[r].block;
                bool allowed=y.open[r] && c.blocks[b].gender==s.gender &&
                    (!s.access || c.rooms[r].access) && (y.fixed[i]<0 || y.fixed[i]==r) &&
                    (y.pinned[i]<0 || y.pinned[i]==b);
                if(mode!="free") {
                    int old=planned[t][i];
                    if(mode=="building") allowed=allowed && b==c.rooms[old].block;
                    if(mode=="floor") allowed=allowed && c.rooms[r].floor==c.rooms[old].floor;
                    if(mode=="room") allowed=allowed && r==old;
                }
                dp[j]=allowed?min(dp[j],switched):inf;
            }
            continuing=true;
        }
        if(s.first<start+(int)years.size() && s.end>start)
            minimum+=*min_element(dp.begin(),dp.end());
    }
    cout << mode << " independent-resident lower bound on moves from an open room: " << minimum << "\n";
}
