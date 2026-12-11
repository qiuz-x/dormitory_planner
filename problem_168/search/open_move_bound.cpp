// Build from the course directory with g++ -std=c++11 -O2 planner.cpp -o planner.exe
// Improve a saved plan: planner.exe input.json candidate.json seed starting-plan.json
#include "course-tools/tools/vendor/json.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
using namespace std;
using Json = nlohmann::json;

struct Student {
    string id, department, gender;
    int first, end;
    bool access;
};
struct Room {
    string id;
    int block, beds, floor, position;
    bool access;
};
struct Block { string id, gender; };
struct Group {
    vector<int> members;
    int priority, fixed;
    bool access;
};
struct Cohort {
    vector<int> members, votes;
    string gender;
    int pin = -1;
    double order = 0;
};
struct Survey {
    int hour=-1, tolerance=-1;
    bool quiet=false, dark=false, light=false, sound=false, noise=false;
    bool privateStudy=false, hosts=false, keep=false;
    int keepCost=0, companyType=0;
    string company;
    int bedtimeCost=0, quietCost=0, darkCost=0, studyCost=0, companyCost=0;
};
struct Campus {
    vector<Survey> survey;
    Json input;
    vector<Student> students;
    vector<Room> rooms;
    vector<Block> blocks;
    map<string,int> studentId, roomId, blockId;

    explicit Campus(const Json& data) : input(data) {
        set<string> accessible, needs;
        for (string r : data.value("step_free_rooms", Json::array())) accessible.insert(r);
        for (string i : data.value("needs_step_free", Json::array())) needs.insert(i);
        map<string,int> floors, positions;
        auto& buildings = data.at("buildings");
        for (auto it = buildings.begin(); it != buildings.end(); ++it) {
            blockId[it.key()] = blocks.size();
            blocks.push_back({it.key(), it.value().at("gender")});
            for (auto& floor : it.value().value("floors", Json::object())) {
                int number = floors.size()+1;
                int position=0;
                for (auto& suite : floor)
                    for (string r : suite) {
                        floors[r]=number;
                        positions[r]=position++;
                    }
            }
        }
        auto& locations = data.at("rooms");
        for (auto it = locations.begin(); it != locations.end(); ++it) {
            string r = it.key(), b = it.value();
            roomId[r] = rooms.size();
            rooms.push_back({r,blockId.at(b),data.at("room_capacity").value(r,4),
                             floors[r],positions[r],accessible.count(r)>0});
        }
        auto& roster = data.at("students");
        for (auto it = roster.begin(); it != roster.end(); ++it) {
            auto& p = it.value();
            studentId[it.key()] = students.size();
            students.push_back({it.key(),p.at("department"),p.at("gender"),
                                p.at("first_year"),p.at("end_year"),needs.count(it.key())>0});
        }
    }
    void readSurveys() {
        survey.resize(students.size());
        if(!input.contains("resident_survey")) return;
        const Json& answers=input.at("resident_survey");
        const Json& w=input.at("weights");
        for(auto it=answers.begin();it!=answers.end();++it) {
            Survey& s=survey[studentId.at(it.key())];
            const Json& a=it.value();
            s.hour=a.value("sleep_hour",-1);
            s.tolerance=a.value("bedtime_tolerance",-1);
            s.quiet=a.value("quiet",false);
            s.dark=a.value("dark",false);
            s.noise=a.value("night_noise",false);
            s.privateStudy=a.value("private_study",false);
            s.hosts=a.value("hosts_study",false);
            s.company=a.value("academic_company",string());
            string late=a.value("late_activity",string());
            s.sound=late=="sound" || late=="both";
            s.light=late=="light" || late=="both";
            string priority=a.value("priority",string());
            auto cost=[&](string wish,string term) {
                int factor=wish==priority ? input.at("survey_priority_multiplier").get<int>() : 1;
                return factor*w.at(term).get<int>();
            };
            s.bedtimeCost=cost("bedtime_tolerance","bedtime_mismatch");
            s.quietCost=cost("quiet","quiet_conflict");
            s.darkCost=cost("dark","dark_conflict");
            s.studyCost=cost("private_study","study_conflict");
            s.keep=a.value("keep_roommate",false);
            if(s.keep) s.keepCost=cost("keep_roommate","lost_roommate");
            if(s.company=="same_department") s.companyType=1;
            if(s.company=="different_department") s.companyType=2;
            s.companyCost=cost("academic_company","academic_mismatch");
        }
    }
    vector<int> readRooms(const Json& mapping) const {
        vector<int> result(students.size(),-1);
        for (auto it=mapping.begin(); it!=mapping.end(); ++it)
            result[studentId.at(it.key())]=roomId.at(it.value().get<string>());
        return result;
    }
};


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
