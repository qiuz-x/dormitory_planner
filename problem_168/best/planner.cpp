// Build from the course directory with g++ -std=c++11 -O2 planner.cpp -o planner.exe
// Usage: planner input.json candidate.json seed starting-plan.json alternative.json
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

#include "ranking_search.h"

// Refine an existing feasible checkpoint using the same command-line arguments
// plus a second plan supplying alternative resident itineraries.
int main(int argc,char** argv) {
    if(argc!=6) return 1;
    ifstream in(argv[1]), checkpoint(argv[4]);
    Json data,plan;
    in>>data;
    checkpoint>>plan;
    Campus campus(data);
    campus.readSurveys();
    RankingSearch optimizer(campus,plan,stoi(argv[3]));
    ifstream second(argv[5]); Json alternate; second>>alternate;
    optimizer.optimize(plan,alternate);
    ofstream out(argv[2]);
    out<<plan.dump();
    return out?0:1;
}
